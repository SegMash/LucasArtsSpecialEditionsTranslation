import io, sys
from collections import Counter

# Load detection results: index, offset, lang, score, text
rows = []
for line in io.open('hints_strings.txt', encoding='utf-8'):
    line = line.rstrip('\n')
    if not line or line.startswith('#'):
        continue
    parts = line.split('\t')
    if len(parts) < 5:
        continue
    rows.append({'idx': int(parts[0]), 'off': parts[1], 'lang': parts[2].lstrip('-'), 'score': parts[3], 'text': parts[4]})

# Only trust lang tags EN/FR/DE/IT/ES; '??' we know are misdetected (actually other langs)
langs = [r['lang'] for r in rows]
N = len(rows)
print('total', N, Counter(langs))

# Strategy: group consecutive identical-language runs. Then within a "hint",
# the language cycle is EN,FR,DE,IT,ES (each run possibly length >=1).
# We pair EN run with the DE run that follows it in the same cycle.
# Walk runs:
runs = []  # (lang, start_idx, length)
i = 0
while i < N:
    j = i
    while j < N and langs[j] == langs[i]:
        j += 1
    runs.append((langs[i], i, j - i))
    i = j

print('num runs:', len(runs))


def norm(lang):
    return lang if lang in ('EN', 'FR', 'DE', 'IT', 'ES') else '??'


# Greedy segmentation into hint-cycles: each cycle = 5 consecutive runs
# whose language should be EN,FR,DE,IT,ES. Pair run 0 (EN) -> run 2 (DE).
cycles = []
i = 0
while i + 4 < len(runs):
    grp = runs[i:i + 5]
    glangs = [norm(g[0]) for g in grp]
    if glangs[0] != 'EN':
        i += 1
        continue
    cycles.append(grp)
    i += 5

print('cycles found:', len(cycles))
eq = sum(1 for c in cycles if len({g[2] for g in c}) == 1)
print('cycles with equal run lengths:', eq, '/', len(cycles))
problems = 0
for c in cycles:
    ls = [g[2] for g in c]
    if len(set(ls)) != 1:
        problems += 1
        if problems <= 40:
            print('  UNEQUAL cycle:', [(g[0], g[1], g[2]) for g in c])
print('unequal cycles:', problems)

# Focus: EN (run 0) vs DE (run 2) length agreement
en_de_ok = 0
en_de_bad = []
for c in cycles:
    en = c[0]; de = c[2]
    if en[2] == de[2] and norm(en[0]) == 'EN' and norm(de[0]) == 'DE':
        en_de_ok += 1
    else:
        en_de_bad.append((en, de))
print('EN/DE length-match cycles:', en_de_ok, '/', len(cycles))
for en, de in en_de_bad[:40]:
    print('  EN/DE MISMATCH:', en, de)

# ---- Robust segmentation from EN anchor, equal-length groups of 5 ----
# Each hint = EN block, FR, DE, IT, ES all of length L (L = leading EN run len).
seg_cycles = []
pos = 0
while pos < N:
    # leading EN run
    if langs[pos] != 'EN':
        # resync: skip stray strings until EN
        pos += 1
        continue
    L = 0
    while pos + L < N and langs[pos + L] == 'EN':
        L += 1
    if pos + 5 * L > N:
        # not enough room; stop
        print('WARN: cycle at', pos, 'L', L, 'would overflow -> remaining', N - pos)
        break
    seg_cycles.append((pos, L))
    pos += 5 * L
print('EN-anchor cycles:', len(seg_cycles), 'covered upto', pos, 'of', N)
if seg_cycles:
    print('sum target:', sum(5 * L for _, L in seg_cycles))
# list any cycle whose 5 groups' languages don't match EN,FR,DE,IT,ES
badlang = 0
for s, L in seg_cycles:
    gl = [norm(langs[s + k * L]) for k in range(5)]
    if gl != ['EN', 'FR', 'DE', 'IT', 'ES']:
        badlang += 1
        if badlang <= 50:
            print('  cycle@', s, 'L', L, 'langs', gl)
print('cycles with unexpected group langs:', badlang)

# Build EN<->DE pairs by fixed group order within each EN-anchor cycle.
# group order is EN, FR, DE, IT, ES; English = group 0, German = group 2.
pairs = []  # (en_idx, de_idx)
for s, L in seg_cycles:
    for k in range(L):
        en_i = s + k
        de_i = s + 2 * L + k
        pairs.append((en_i, de_i))

print('total EN<->DE pairs:', len(pairs))
print()
print('=== spot-check 25 pairs (EN  <->  DE) ===')
for en_i, de_i in pairs[:25]:
    en = rows[en_i]['text']
    de = rows[de_i]['text']
    print(f'  EN[{en_i:4d}] {en[:55]}')
    print(f'  DE[{de_i:4d}] {de[:55]}')
    print()

