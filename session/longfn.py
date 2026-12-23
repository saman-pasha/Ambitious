#!/usr/bin/env python3
"""longfn.py [MIN] FILE... -- the functions of C files by length, longest first (a brace at column 0 opens and closes one)."""
import re, sys
a = sys.argv[1:]; least = int(a.pop(0)) if a and a[0].isdigit() else 150
rows = []
for f in a:
    ls = open(f, encoding='utf-8').read().split('\n'); start = None
    for i, l in enumerate(ls):
        if start is None and l.endswith('{') and l[:1] not in ' \t#/}' and '(' in l and '=' not in l.split('(')[0]:
            m = re.search(r'([A-Za-z_][A-Za-z_0-9]*)\(', l); start = (i, m.group(1) if m else l)
        elif start is None and l == '{' and i and ls[i - 1].rstrip().endswith(')'):
            j = i - 1
            while j and ls[j][:1] in ' \t': j -= 1
            m = re.search(r'([A-Za-z_][A-Za-z_0-9]*)\(', ls[j]); start = (j, m.group(1) if m else ls[j])
        elif start is not None and l == '}':
            rows.append((i - start[0] + 1, f.replace('/home/user/Ambitious/src/', ''), start[1], start[0] + 1)); start = None
rows.sort(reverse=True)
for n, f, g, at in rows:
    if n >= least: print(f'{n:6d} {f}:{at} {g}')
print(f'-- {sum(1 for r in rows if r[0] >= least)} of {len(rows)} functions have {least} lines or more; they hold {sum(r[0] for r in rows if r[0] >= least)} of {sum(r[0] for r in rows)} lines')
