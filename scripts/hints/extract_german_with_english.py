#!/usr/bin/env python3
"""
Pair each German hint string with its English source, for easier translation.

Why this works
--------------
The text pool groups every hint's strings by language, in a fixed order:

    EN block, FR block, DE block, IT block, ES block

All five blocks of one hint have the SAME number of strings (the number of
hint detail levels), and the detail-level-k string in the English block
corresponds to the detail-level-k string in the German block.

So for each hint we can map  German[index]  <->  English[index]  one-to-one,
which lets a translator work from the (easier) English text while still
injecting by the German string index.

The segmentation is anchored on the English block length, which is the most
reliable signal (English is easy to detect), and does NOT depend on perfect
language tagging of the other blocks.

Output
------
hints_german_with_english.txt   format:  <de_index> <TAB> <english source>
The translator replaces the English with Hebrew and feeds the result to
inject_hints.py (the file is already keyed by German indices).

Usage
-----
  python extract_german_with_english.py [monkey1.hints] [hints_strings.txt]
                                        [hints_german_with_english.txt]
"""
import io
import sys

STR_BASE = 0xabac
TEXT_START = 0xc250


def read_rows(path):
    rows = []
    for line in io.open(path, encoding='utf-8'):
        line = line.rstrip('\n')
        if not line or line.startswith('#'):
            continue
        parts = line.split('\t')
        if len(parts) < 5:
            continue
        rows.append({'idx': int(parts[0]), 'lang': parts[2].lstrip('-'),
                     'text': parts[4]})
    return rows


def main():
    hints_path = sys.argv[1] if len(sys.argv) > 1 else 'monkey1.hints'
    strings_path = sys.argv[2] if len(sys.argv) > 2 else 'hints_strings.txt'
    out_path = sys.argv[3] if len(sys.argv) > 3 else 'hints_german_with_english.txt'

    rows = read_rows(strings_path)
    langs = [r['lang'] for r in rows]
    N = len(rows)

    # Fill '??' (undetected) tags from neighbours so they don't break a block.
    # An undetected string almost always belongs to the block around it.
    for i in range(N):
        if langs[i] != '??':
            continue
        # nearest confidently-tagged neighbour on each side
        left = next((langs[j] for j in range(i - 1, -1, -1) if langs[j] != '??'), None)
        right = next((langs[j] for j in range(i + 1, N) if langs[j] != '??'), None)
        if left == right and left is not None:
            langs[i] = left
        elif right is not None:
            langs[i] = right
        elif left is not None:
            langs[i] = left

    # Segment into hint cycles anchored on leading EN runs, each cycle =
    # 5 equal-length language blocks (EN, FR, DE, IT, ES).
    pos = 0
    pairs = []          # (en_idx, de_idx)
    unpaired_de = []    # German indices we could not pair
    used_de = set()
    while pos < N:
        if langs[pos] != 'EN':          # resync to the next English block
            pos += 1
            continue
        L = 0
        while pos + L < N and langs[pos + L] == 'EN':
            L += 1
        if L == 0 or pos + 5 * L > N:    # not enough room for a full cycle
            break
        for k in range(L):
            en_i = pos + k
            de_i = pos + 2 * L + k
            pairs.append((en_i, de_i))
            used_de.add(de_i)
        pos += 5 * L

    # German indices that detection flagged but that were not paired.
    de_indices = [r['idx'] for r in rows if r['lang'] == 'DE']
    unpaired_de = [i for i in de_indices if i not in used_de]

    # Write the bilingual work file: <de_index>\t<english source>
    # Unpaired German strings fall back to their own German text (marked
    # [NO-EN]) so the file still covers every German string.
    by_idx = {r['idx']: r for r in rows}
    with io.open(out_path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# de_index\tenglish_source     '
                '(replace the English with Hebrew, then pass this file to '
                'inject_hints.py; column 1 stays the German index)\n')
        for en_i, de_i in pairs:
            en_text = rows[en_i]['text'].replace('\\', '\\\\').replace('\t', '\\t')
            f.write(f'{de_i}\t{en_text}\n')
        for de_i in unpaired_de:
            de_text = by_idx[de_i]['text'].replace('\\', '\\\\').replace('\t', '\\t')
            f.write(f'{de_i}\t[NO-EN] {de_text}\n')

    print(f'Total strings: {len(rows)}')
    print(f'EN<->DE pairs written: {len(pairs)}')
    print(f'German indices: {len(de_indices)}  '
          f'(unpaired, written with [NO-EN] German fallback: {len(unpaired_de)})')
    if unpaired_de:
        print('  unpaired German indices (match them by meaning to the '
              'English hint):', unpaired_de[:30])
    print(f'Wrote {out_path}')


if __name__ == '__main__':
    main()

