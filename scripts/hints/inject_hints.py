#!/usr/bin/env python3
"""
Inject translated strings back into a Monkey Island 1 SE .hints file.

Pipeline
--------
1. Parse the ORIGINAL .hints file: locate every string in the text pool
   (16-byte aligned, NUL-terminated) -> list of {offset, raw}.
2. Read a translation file (index<TAB>text). Only strings whose index is
   present get replaced; all others stay byte-identical.
3. Encode each translated string to the game's custom single-byte Hebrew
   encoding via HEBREW_TO_CODE (scripts/fonts/hebrew_mapping.py).
4. Rebuild the text pool preserving ORDER and 16-byte alignment, recording
   old_offset -> new_offset for every string start.
5. In the header/pointer region (0x08 .. TEXT_START - 1) rewrite every 32-bit
   little-endian value V for which (V + STR_BASE) equals an OLD string start,
   replacing it with (new_start - STR_BASE).  All other bytes are untouched.
6. Write the new .hints file.

This keeps the (count,offset) block semantics perfectly because block start
offsets are remapped to the same logical string and counts are unchanged.

Usage
-----
  python inject_hints.py ORIGINAL.hints TRANSLATIONS.txt OUT.hints

TRANSLATIONS.txt format (UTF-8 text file, one per line):
  <index><TAB><translated text>
Lines starting with '#' and blank lines are ignored.  Use \\t for a literal
tab and \\\\ for a backslash inside the text.

Encoding
--------
Each translated character is written as a single byte using the game's custom
Hebrew encoding (HEBREW_TO_CODE from scripts/fonts/hebrew_mapping.py):
  * Hebrew letter          -> HEBREW_TO_CODE[letter]
  * ASCII 0x20-0x7E         -> the ASCII byte itself (space, punctuation, digits)
  * any other character     -> reported as a warning and skipped
"""
import struct
import sys
import os
import argparse
import importlib.util as _il

STR_BASE = 0xabac
TEXT_START = 0xc250

# ---- Load the Hebrew char-code table (same custom mapping the game uses) ----
BASE_DIR = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
_mapping_path = os.path.join(BASE_DIR, 'scripts', 'fonts', 'hebrew_mapping.py')
_mapping_spec = _il.spec_from_file_location('hebrew_mapping', _mapping_path)
if _mapping_spec is None or _mapping_spec.loader is None:
    raise SystemExit(f'Cannot load Hebrew mapping from {_mapping_path}')
_mapping_mod = _il.module_from_spec(_mapping_spec)
_mapping_spec.loader.exec_module(_mapping_mod)
HEBREW_TO_CODE: dict = _mapping_mod.HEBREW_TO_CODE

# Characters that could not be encoded, collected for a single end-of-run report.
_encode_warnings: list = []


def encode_he_text(text: str) -> bytes:
    """Encode a Hebrew/mixed string to the game's custom single-byte encoding.

    Per character:
      * Hebrew letter              -> HEBREW_TO_CODE[letter]
      * ASCII 0x20-0x7E            -> the ASCII byte itself
      * anything else              -> its Windows-1252 byte (Western-European
                                      letters such as ae/oe/ue/ss and accented
                                      characters are preserved unchanged)

    Preserving non-Hebrew characters via cp1252 matters: it lets an untranslated
    (e.g. German) string be re-injected byte-for-byte, and keeps Latin letters /
    punctuation that appear inside a Hebrew translation.  Only characters that
    are neither Hebrew nor representable in cp1252 are reported as skipped.

    Text is reversed for right-to-left display, but ONLY when the string actually
    contains Hebrew letters.  Pure Latin/punctuation strings are written in their
    natural order, so re-injecting an untranslated file stays byte-identical.
    """
    if any(ch in HEBREW_TO_CODE for ch in text):
        # Reverse text for RTL display in the left-to-right renderer
        text = text[::-1]
        pass
    out = bytearray()
    for ch in text:
        if ch in HEBREW_TO_CODE:
            out.append(HEBREW_TO_CODE[ch] & 0xFF)
        elif 0x20 <= ord(ch) <= 0x7E:
            out.append(ord(ch))
        else:
            try:
                out.extend(ch.encode('cp1252'))
            except UnicodeEncodeError:
                _encode_warnings.append(ch)
    return bytes(out)


def align16(x):
    return (x + 15) & ~15


def parse_pool(data):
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
        strings.append({'offset': p, 'raw': data[p:j]})
        p = j
    return strings


def load_translations(path):
    """Parse '<index><sep><text>' lines.

    Accepts a TAB, '=', or one-or-more spaces as the separator after the
    leading integer index, so files produced by different editors / exports
    all load.  Only the FIRST separator after the index is consumed, so spaces
    inside the translated text are preserved.
    """
    import re
    line_re = re.compile(r'^\s*(\d+)(?:\t|=| +)(.*)$')
    trans = {}
    with open(path, 'r', encoding='utf-8') as f:
        for line in f:
            line = line.rstrip('\r\n')
            if not line or line.lstrip().startswith('#'):
                continue
            m = line_re.match(line)
            if not m:
                continue
            idx = int(m.group(1))
            text = m.group(2)
            text = text.replace('\\t', '\t').replace('\\\\', '\\')
            trans[idx] = text
    return trans


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('original')
    ap.add_argument('translations')
    ap.add_argument('output')
    ap.add_argument('--report-missing', action='store_true',
                    help='print translation indices that exceed the string count')
    ap.add_argument('--pad-to-original', action='store_true',
                    help='pad each translated string (with spaces, before the '
                         'NUL) to its original byte length so NO string moves '
                         'and no pointer needs remapping. Safest against '
                         'crashes but fails if a translation is longer than the '
                         'original.')
    args = ap.parse_args()

    with open(args.original, 'rb') as f:
        data = f.read()

    header = bytearray(data[:TEXT_START])
    strings = parse_pool(data)
    print(f'Original strings: {len(strings)}')

    trans = load_translations(args.translations)
    print(f'Loaded {len(trans)} translations (encoding=HEBREW_TO_CODE)')

    # Build new pool, preserving order + 16-byte alignment
    new_pool = bytearray()
    old_to_new = {}
    replaced = 0
    too_long = []
    new_len_of = []          # actual encoded length written for each string
    for i, s in enumerate(strings):
        old_off = s['offset']
        start_in_pool = TEXT_START + len(new_pool)
        old_to_new[old_off] = start_in_pool

        if i in trans:
            new_raw = bytearray(encode_he_text(trans[i]))
            replaced += 1
            if args.pad_to_original:
                orig_len = len(s['raw'])
                if len(new_raw) > orig_len:
                    too_long.append((i, len(new_raw), orig_len))
                else:
                    new_raw.extend(b' ' * (orig_len - len(new_raw)))
            new_raw = bytes(new_raw)
        else:
            new_raw = s['raw']
        new_len_of.append(len(new_raw))

        slot = bytearray(new_raw)
        slot.append(0)  # NUL terminator
        # pad up to 16-byte boundary relative to absolute file position
        cur_end_abs = TEXT_START + len(new_pool) + len(slot)
        pad = align16(cur_end_abs) - cur_end_abs
        slot.extend(b'\x00' * pad)
        new_pool.extend(slot)

    print(f'Replaced {replaced} strings')
    if too_long:
        print(f'WARNING: {len(too_long)} translation(s) are LONGER than the '
              f'original and cannot be padded to keep the slot size:')
        for i, got, want in too_long[:20]:
            print(f'   index {i}: encoded {got} bytes > original {want} bytes')
        print('   Re-run without --pad-to-original (pointer remapping) or '
              'shorten these strings.')

    # ---- Remap ALL text references in the header region --------------------
    # The header contains not only pointers to string *starts* but also
    # pointers to positions *inside* a string (e.g. the per-object word table
    # stores hash -> pointer-to-word).  Those intra-string pointers must move
    # together with the string, otherwise they dangle after a length change
    # and the game crashes.
    #
    # Strategy: for every 32-bit value V in the header, compute P = V + BASE.
    # If P falls inside (or exactly at the end of) an OLD string, rewrite V so
    # it points to the SAME relative position in the string's NEW location.
    # Offsets that now fall past a (possibly shorter) translated string are
    # clamped to the new string's terminator, so they never dangle.
    #
    # For untranslated strings the new location == old location, so P maps to
    # itself and the file stays byte-identical (sanity round-trip).
    import bisect
    old_spans = []          # (old_start, old_end) old_end = index of NUL
    for i, s in enumerate(strings):
        old_spans.append((s['offset'], s['offset'] + len(s['raw'])))
    span_starts = [sp[0] for sp in old_spans]
    # new start/length for each string, in the same order
    new_start_of = [old_to_new[s['offset']] for s in strings]
    # new_len_of was collected while building the pool (exact written length)

    remapped = 0
    clamped = 0
    for off in range(8, TEXT_START - 3, 4):
        v = struct.unpack_from('<I', header, off)[0]
        P = v + STR_BASE
        if P < TEXT_START or P > len(data):
            continue
        # locate the old string whose span [start, end] contains P
        idx = bisect.bisect_right(span_starts, P) - 1
        if idx < 0:
            continue
        o_start, o_end = old_spans[idx]
        if not (o_start <= P <= o_end):
            continue
        delta = P - o_start
        n_start = new_start_of[idx]
        n_len = new_len_of[idx]
        if delta > n_len:
            delta = n_len          # clamp past-end references to the terminator
            clamped += 1
        new_v = (n_start + delta) - STR_BASE
        if new_v != v:
            struct.pack_into('<I', header, off, new_v)
            remapped += 1
    print(f'Remapped {remapped} pointer values '
          f'({clamped} clamped to new string end)')

    out = bytes(header) + bytes(new_pool)
    # Match the original file style: end right after the last string's NUL.
    out = out.rstrip(b'\x00') + b'\x00'
    with open(args.output, 'wb') as f:
        f.write(out)
    print(f'Wrote {args.output} ({len(out)} bytes, was {len(data)})')

    if _encode_warnings:
        # Build an ASCII-safe list of the code points so this never trips up
        # a non-UTF-8 console.
        uniq = sorted({ord(ch) for ch in _encode_warnings})
        pretty = ', '.join(f'U+{c:04X}' for c in uniq)
        print(f'WARNING: {len(_encode_warnings)} character(s) could not be '
              f'encoded and were skipped: {pretty}')
        print('Add their code points to HEBREW_TO_CODE in '
              'scripts/fonts/hebrew_mapping.py if they should be rendered.')

    if args.report_missing:
        missing = [k for k in trans if k >= len(strings)]
        if missing:
            print('WARNING: translation indices beyond string count:',
                  missing[:20])


if __name__ == '__main__':
    main()
