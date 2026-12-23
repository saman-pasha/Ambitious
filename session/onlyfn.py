#!/usr/bin/env python3
"""onlyfn.py FILE OUT LO HI: FILE with the bodies of its functions LO..HI-1 kept, every other a prototype; prints how many it has"""
import re, sys
src = open('/tmp/claude-0/s/892025117140/scratchpad/fwdproto.py').read().replace('\nmain()\n', '\n')
argv, sys.argv = sys.argv, ['x', '/dev/null']
exec(src)
path, out, lo, hi = argv[1], argv[2], int(argv[3]), int(argv[4])
raw = open(path, encoding='utf-8', errors='replace').read()
b = blank(raw)
b = re.sub(r'^[ \t]*#(?:[^\n\\]|\\\n|\\.)*', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), b, flags=re.M)
fns, depth, start = [], 0, 0
for m in re.finditer(r'[{}]', b):
    if m.group(0) == '{':
        if depth == 0:
            head = b[:m.start()].rstrip()
            isfn = head.endswith(')')
            start = m.start()
        depth += 1
    else:
        depth -= 1
        if depth == 0 and isfn: fns.append((start, m.end()))
if argv[4:] and lo < 0: print(len(fns)); sys.exit()
res, pos = [], 0
for k, (a, z) in enumerate(fns):
    if lo <= k < hi: continue
    res.append(raw[pos:a].rstrip() + ';' + '\n' * raw.count('\n', a, z)); pos = z
res.append(raw[pos:])
open(out, 'w', encoding='utf-8').write(''.join(res))
if hi - lo == 1:
    a, z = fns[lo]; h = raw.rfind('\n\n', 0, a); print(re.sub(r'\s+', ' ', raw[max(h, a - 200):a]).strip()[-150:], raw.count('\n', a, z), 'lines')
