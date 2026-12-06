import struct, sys, io

STR_BASE = 0xabac
TEXT_START = 0xc250

with open('monkey1.hints', 'rb') as f:
    data = f.read()
n = len(data)

# Parse string pool
strings = []  # (offset, raw)
p = TEXT_START
while p < n:
    if data[p] == 0:
        p += 1; continue
    j = p
    while j < n and data[j] != 0:
        j += 1
    strings.append((p, data[p:j]))
    p = j
sid = {off: i for i, (off, _) in enumerate(strings)}

def text(raw):
    return raw.decode('cp1252', errors='replace')

# Collect block descriptors (count, offset) from header: pattern where value at dw k is a
# small count and dw k+1 is an offset that maps to a string start.
dw = []
o = 8
while o < TEXT_START - 3:
    dw.append(struct.unpack_from('<I', data, o)[0]); o += 4

blocks = []  # (start_index, count, dword_pos)
for k in range(len(dw) - 1):
    cnt = dw[k]; off = dw[k+1]
    if 1 <= cnt <= 200 and (off + STR_BASE) in sid:
        blocks.append((sid[off + STR_BASE], cnt, k))

blocks.sort()
print(f'total strings: {len(strings)}')
print(f'block descriptors: {len(blocks)}')

# Show the first ~25 blocks and what they cover
for start, cnt, k in blocks[:30]:
    seg = strings[start:start+cnt]
    langs_first_chars = ''.join(text(r)[:1] for _, r in seg)
    print(f'  start={start:4d} count={cnt:3d}  -> idx {start}..{start+cnt-1}')
    for i,(off,r) in enumerate(seg):
        print(f'       {start+i:4d}: {text(r)[:60]}')
    print()
