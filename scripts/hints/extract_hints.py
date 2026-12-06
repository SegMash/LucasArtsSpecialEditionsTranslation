#!/usr/bin/env python3
"""
Extract all localized strings from a Monkey Island 1 SE (2009) .hints file.

File layout (reverse-engineered from monkey1.hints):
  offset 0x00 : uint32 count        (number of hint triggers, 242 in the shipped file)
  offset 0x04 : uint32 recsize      (size of a hint record, 12)
  offset 0x08 : header/pointer region. Contains many 32-bit little-endian values.
                A string reference is stored as:  file_offset = value + STR_BASE
                where STR_BASE = 0xabac  and file_offset points at the *start*
                of a 16-byte aligned, NUL-terminated string in the text pool.
  offset TEXT_START (0xc250):
                the text pool: a sequence of NUL-terminated strings, each
                padded with 0x00 up to the next 16-byte boundary.
                The strings are stored in file order; the game reads groups of
                them (by byte offset + count) so ORDER MUST BE PRESERVED.

There are 5 languages. The pool stores each hint's text for every language
grouped together. We detect the language of every string heuristically and
write everything (index, offset, language, text) to a tab file so the German
ones can be translated and then re-injected.
"""
import struct
import sys
import os

STR_BASE = 0xabac
TEXT_START = 0xc250

# ---- language detection (heuristic) -------------------------------------
DE = set('der die das und nicht du mit auf den ist musst solltest zum zur ein eine einen dem des bei für über dich dir was wie noch auch kannst geh hol brauchst verhindere benutzen muss gibt werden wird sind im an es er sie wir ihr mein dein dieser diese dieses jetzt hier dort oder aber wenn dann nur sehr mehr sieh lass nimm gib'.split())
FR = set('tu vous le la les de des du et est pour avec dans sur pas ne il elle va dois devrais faut au aux chez cette ton ta tes ce qui que quoi plus sans son sa ses mon ma mes une un'.split())
IT = set('devi dovresti il la lo gli di e che per con non un una su nel al va fermare serve prendi dei delle questo questa sono essere hai puoi fare vai qui cosa come piu'.split())
ES = set('tienes que debes deberias el la los las y para con en no un una del al ve ir consigue recoge donde mas pero es son esta este esto hay tu tus su sus lo le se te me mi'.split())
EN = set('the you to and is of a need should go with be on it in that this your his her their are will can must have has find get talk use wait ask door'.split())


def _words(t):
    t = t.lower()
    out = []
    for ch in t:
        out.append(ch if ch.isalpha() else ' ')
    return ''.join(out).split()


def detect_language(t):
    ws = _words(t)
    if not ws:
        return '??', 0
    sc = {'DE': 0, 'FR': 0, 'IT': 0, 'ES': 0, 'EN': 0}
    for w in ws:
        if w in DE: sc['DE'] += 1
        if w in FR: sc['FR'] += 1
        if w in IT: sc['IT'] += 1
        if w in ES: sc['ES'] += 1
        if w in EN: sc['EN'] += 1
    # Distinctive accented letters are strong signals.
    if any(c in t for c in 'äöüßÄÖÜ'): sc['DE'] += 3
    if any(c in t for c in 'ñáíóúÁÍÓÚ'): sc['ES'] += 3
    if any(c in t for c in 'àèìòùÀÈÌÒÙ'): sc['IT'] += 1; sc['FR'] += 1
    if 'ç' in t or 'Ç' in t: sc['FR'] += 2
    if 'é' in t or 'ê' in t or 'â' in t or 'î' in t or 'ô' in t: sc['FR'] += 1
    best = max(sc, key=sc.get)
    # All-zero tie: no usable signal -> unknown (do NOT guess German).
    if sc[best] == 0:
        return '??', 0
    # Ties between languages: mark uncertain.
    top = [k for k, v in sc.items() if v == sc[best]]
    if len(top) > 1:
        return best, -sc[best]  # negative score => ambiguous
    return best, sc[best]


# ---- pool parsing -------------------------------------------------------
def parse_pool(data):
    """Return list of dicts: {offset, raw(bytes incl no null), text(latin1)}."""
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
        strings.append({'offset': p, 'raw': raw})
        p = j
    return strings


def main():
    hints_path = sys.argv[1] if len(sys.argv) > 1 else 'monkey1.hints'
    out_txt = sys.argv[2] if len(sys.argv) > 2 else 'hints_strings.txt'
    out_de = sys.argv[3] if len(sys.argv) > 3 else 'hints_german.txt'

    with open(hints_path, 'rb') as f:
        data = f.read()

    strings = parse_pool(data)
    print(f'Parsed {len(strings)} strings from text pool '
          f'(0x{TEXT_START:x}..0x{len(data):x})')

    rows = []
    for i, s in enumerate(strings):
        # The shipped files use Windows-1252 for the Western-European languages.
        text = s['raw'].decode('cp1252', errors='replace')
        lang, score = detect_language(text)
        rows.append((i, s['offset'], lang, score, text))

    # Full dump: index<TAB>offset<TAB>lang<TAB>score<TAB>text
    with open(out_txt, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# index\toffset\tlang\tscore\ttext\n')
        for i, off, lang, score, text in rows:
            # escape tab/newline (there shouldn't be any, but be safe)
            safe = text.replace('\\', '\\\\').replace('\t', '\\t')
            f.write(f'{i}\t0x{off:06x}\t{lang}\t{score}\t{safe}\n')

    # German only: index<TAB>german text   (for translators)
    de_count = 0
    with open(out_de, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# index\tgerman_text\n')
        for i, off, lang, score, text in rows:
            if lang == 'DE':
                safe = text.replace('\\', '\\\\').replace('\t', '\\t')
                f.write(f'{i}\t{safe}\n')
                de_count += 1

    # Uncertain strings (no usable language signal) for manual review.
    unc = [r for r in rows if r[2] == '??']
    if unc:
        with open(out_de + '.uncertain', 'w', encoding='utf-8', newline='\n') as f:
            f.write('# index\ttext  (language could not be detected)\n')
            for i, off, lang, score, text in unc:
                safe = text.replace('\\', '\\\\').replace('\t', '\\t')
                f.write(f'{i}\t{safe}\n')

    from collections import Counter
    dist = Counter(r[2] for r in rows)
    print('Language distribution:', dict(dist))
    print(f'Wrote {out_txt} (all strings)')
    print(f'Wrote {out_de} ({de_count} German strings)')


if __name__ == '__main__':
    main()
