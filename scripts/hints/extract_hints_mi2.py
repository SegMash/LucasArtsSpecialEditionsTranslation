#!/usr/bin/env python3
"""
Extract the ENGLISH hint messages from a Monkey Island 2 SE (2010) .hints file.

File layout (reverse-engineered from monkey2.hints):
  offset 0x00 : uint32 count        (number of hint triggers, 318 in the shipped file)
  offset 0x04 : uint32 recsize      (size of a hint record, 12)
  offset 0x08 : header / pointer region.
  offset TEXT_START (0x12A20):
                the text pool: a flat sequence of NUL-terminated strings, each
                16-byte aligned and zero-padded to the next boundary.  Order
                must be preserved (the game reads groups by offset + count).

Layout of the pool (same scheme as Monkey Island 1):
  The text pool holds, for every hint, five consecutive language blocks in a
  fixed order:

        EN block, FR block, DE block, IT block, ES block

  and then repeats for the next hint (EN, FR, DE, IT, ES, EN, ...).

  NOTE: the blocks are NOT always the same length (the English block is
  sometimes shorter than the translated blocks), so we do NOT assume a fixed
  per-hint length.  Instead we classify every string's language and walk the
  pool following the repeating EN->FR->DE->IT->ES cycle:

    * a string whose language equals the next block in the cycle starts that
      block;
    * a string whose language jumps AHEAD (e.g. a whole language block was
      missed by the classifier) also advances the cycle to that block;
    * a string whose language looks EARLIER than the current block is treated
      as classifier noise and kept inside the current block.

  The English hint messages are exactly the EN blocks produced by that walk.

Usage
-----
  python extract_hints_mi2.py [monkey2.hints] [hints_mi2_english.txt]
                              [hints_mi2_strings.txt]

  hints_mi2_english.txt : index<TAB>english_text   (the English hint messages)
  hints_mi2_strings.txt : index<TAB>offset<TAB>block<TAB>text   (full dump)
"""
import struct
import sys

# ---- reverse-engineered constants for monkey2.hints ---------------------
STR_BASE = 0x12A1D
TEXT_START = 0x12A20

ORDER = ['EN', 'FR', 'DE', 'IT', 'ES']   # fixed cycle of the 5 blocks per hint


def parse_pool(data):
    """Return list of dicts: {offset(int), raw(bytes), text(str)}."""
    n = len(data)
    strings = []
    p = TEXT_START
    while p < n:
        if data[p] == 0:
            p += 1
            continue
        j = p
        while j < n and data[j] != 0:
            j += 1
        raw = data[p:j]
        # Shipped file uses Windows-1252 for the Western-European languages.
        strings.append({'offset': p, 'raw': raw,
                        'text': raw.decode('cp1252', errors='replace')})
        p = j
    return strings


# ---- per-string language detection (heuristic) --------------------------
# A word-frequency vote across all five languages plus distinctive accented
# letters.  Weak words shared across languages (e.g. French "on"/"un") are
# deliberately left OUT of the English list so they are not mistaken for EN.
_FR = set("tu vous le la les de des du et est pour avec dans sur pas ne il "
          "elle va dois devrais faut au aux chez cette ton ta tes ce qui que "
          "quoi plus sans son sa ses mon ma mes une un on regarde essuie "
          "present maintenant derriere chambre fouiller devrait pourrait etre "
          "quelque chose ici ramasser moyen".split())
_DE = set("der die das und nicht du mit auf den ist musst solltest zum zur "
          "ein eine einen dem des bei dich dir was wie noch auch kannst geh "
          "hol brauchst benutzen muss gibt werden wird sind im an es er sie "
          "wir ihr mein dein dieser diese dieses jetzt hier dort oder aber "
          "wenn dann nur sehr mehr sieh lass nimm gib sprich versuche hole "
          "vielleicht seinen zimmer".split())
_IT = set("devi dovresti il lo gli di e che per con non una su nel al va "
          "fermare serve prendi dei delle questo questa sono essere hai puoi "
          "fare vai qui cosa come piu cerca tieni forse puo dovrebbe camera "
          "proprio dietro".split())
_ES = set("tienes debes deberias el los las y para en no una del al ve ir "
          "consigue recoge donde mas pero es son esta este esto hay tu tus su "
          "sus lo le se te me mi mantén busca tal vez podrias habitacion "
          "detras".split())
_EN = set("the you your to and is it of a need should go with be on that "
          "this his her their are will can must have has find get talk use "
          "wait ask door from take look pick up something more about try "
          "people there here what where when why how an into out would could "
          "maybe perhaps near inside behind just now check see back".split())


def detect_block_language(text):
    """Return one of 'EN','FR','DE','IT','ES' (best guess) for a hint string."""
    # Distinctive accented letters are strong, near-unambiguous signals.
    if any(c in text for c in 'äöüßÄÖÜ'):
        return 'DE'
    if any(c in text for c in 'ñáíóúÁÍÓÚ'):
        return 'ES'
    if 'ç' in text:
        return 'FR'
    tl = text.lower()
    words = ''.join(c if c.isalpha() else ' ' for c in tl).split()
    sc = {'EN': 0, 'FR': 0, 'DE': 0, 'IT': 0, 'ES': 0}
    for w in words:
        if w in _EN: sc['EN'] += 1
        if w in _FR: sc['FR'] += 1
        if w in _DE: sc['DE'] += 1
        if w in _IT: sc['IT'] += 1
        if w in _ES: sc['ES'] += 1
    # French/Italian-style accents nudge FR/IT.
    if any(c in text for c in 'éèêâîôûàù'):
        sc['FR'] += 1
        sc['IT'] += 1
    best = max(sc, key=sc.get)
    return best if sc[best] > 0 else 'EN'   # default to EN when undecided


def segment_blocks(strings):
    """Segment the pool into language blocks following the EN,FR,DE,IT,ES cycle.

    Returns a list of ``(lang_name, start, end)`` tuples covering the pool.
    """
    langs = [detect_block_language(s['text']) for s in strings]
    idx = {name: k for k, name in enumerate(ORDER)}
    N = len(strings)
    blocks = []
    expected = 0            # index in ORDER of the block we are currently in
    start = 0
    for i in range(N):
        li = idx[langs[i]]
        if li == expected:
            continue                                   # same block, keep going
        if li == (expected + 1) % 5 or li > expected or (expected == 4 and li == 0):
            # Advance to the next (or a later) block; close the current one.
            if i > start:
                blocks.append((ORDER[expected], start, i))
            expected = li
            start = i
        else:
            # li < expected: likely classifier noise; keep it in the block.
            pass
    if start < N:
        blocks.append((ORDER[expected], start, N))
    return blocks


def main():
    hints_path = sys.argv[1] if len(sys.argv) > 1 else 'monkey2.hints'
    out_en = sys.argv[2] if len(sys.argv) > 2 else 'hints_mi2_english.txt'
    out_all = sys.argv[3] if len(sys.argv) > 3 else 'hints_mi2_strings.txt'

    with open(hints_path, 'rb') as f:
        data = f.read()

    count = struct.unpack_from('<I', data, 0)[0]
    recsize = struct.unpack_from('<I', data, 4)[0]
    print(f'Header: count={count} recsize={recsize} '
          f'STR_BASE=0x{STR_BASE:x} TEXT_START=0x{TEXT_START:x} '
          f'filesize=0x{len(data):x}')

    strings = parse_pool(data)
    print(f'Parsed {len(strings)} strings from text pool '
          f'(0x{TEXT_START:x}..0x{len(data):x})')

    blocks = segment_blocks(strings)
    en_blocks = [b for b in blocks if b[0] == 'EN']
    print(f'Segmented into {len(blocks)} block(s); {len(en_blocks)} English block(s)')

    # Full dump: label each string's block (for verification).
    block_of = {}
    for name, a, b in blocks:
        for i in range(a, b):
            block_of[i] = name
    with open(out_all, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# index\toffset\tblock\ttext\n')
        for i, s in enumerate(strings):
            safe = s['text'].replace('\\', '\\\\').replace('\t', '\\t')
            f.write(f'{i}\t0x{s["offset"]:06x}\t{block_of.get(i, "?")}\t'
                    f'{safe}\n')

    # English-only messages: every string inside an EN block.
    en_lines = []
    for name, a, b in en_blocks:
        for i in range(a, b):
            safe = (strings[i]['text']
                    .replace('\\', '\\\\').replace('\t', '\\t'))
            en_lines.append((i, safe))
    with open(out_en, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# index\tenglish_text\n')
        for i, text in en_lines:
            f.write(f'{i}\t{text}\n')

    print(f'Wrote {out_all} (all {len(strings)} strings with block labels)')
    print(f'Wrote {out_en} ({len(en_lines)} English hint messages)')


if __name__ == '__main__':
    main()
