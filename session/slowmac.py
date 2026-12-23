#!/usr/bin/env python3
"""slowmac.py -- for each unit of Ambitious, the macros it uses whose bodies (or a macro's they name, six deep) hold what makes
cicilang 1.6.188+ walk the whole file for every identifier (dr_macro_holds: a specifier's word, an attribute, a floating zero)"""
import re, os, sys, subprocess, glob
R = '/home/user/Ambitious/src/'
SPEC = set('const volatile restrict static extern inline unsigned signed short register typedef struct union enum _Atomic _Thread_local __thread thread_local'.split())
def strip(t):
    # comments become blanks; strings and character constants are read whole, so that a "/*" or a "//" inside one opens nothing
    return re.sub(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|/\*.*?\*/|//[^\n]*', lambda m: re.sub(r'[^\n]', ' ', m.group(0)) if m.group(0)[0] == '/' else m.group(0), t, flags=re.S)
def defs(t):
    d = {}
    for m in re.finditer(r'^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)((?:[^\n\\]|\\\n|\\.)*)', t, re.M): d.setdefault(m.group(1), []).append(m.group(2).replace('\\\n', ' '))
    return d
def toks(body): return re.findall(r'"(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\'|\.?\d[\w.]*|[A-Za-z_]\w*|\S', body)
def why(body):
    for w in toks(body):
        if w in SPEC: return w
        if w in ('__attribute__', '__attribute'): return w
        if re.fullmatch(r'0*\.?0*(?:[eE][+-]?\d+)?[fFlL]?', w) and ('.' in w or 'e' in w.lower()) and any(c.isdigit() for c in w): return 'zero ' + w
        m = re.fullmatch(r'(\d+)[uUlL]*', w)
        if m and int(m.group(1)) >= 2**63: return 'literal ' + w
    return None
def closure(path, seen):
    t = strip(open(path, encoding='utf-8', errors='replace').read()); out = [(path, t)]
    for m in re.finditer(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', t, re.M):
        q = os.path.normpath(os.path.join(os.path.dirname(path), m.group(1)))
        if os.path.exists(q) and q not in seen: seen.add(q); out += closure(q, seen)
    return out
units = sys.argv[1:] or sorted(glob.glob(R + '*/*.c'))
allm = {}
for u in units:
    files = closure(u, {u}); ds = {}
    for p, t in files:
        for k, v in defs(t).items(): ds.setdefault(k, []).extend((p, b) for b in v)
    sysh = sorted(set(re.findall(r'^[ \t]*#[ \t]*include[ \t]+<([\w/]+\.h)>', '\n'.join(t for _, t in files), re.M)))
    r = subprocess.run(['cc', '-E', '-dM', '-xc', '-'], input=''.join(f'#include <{h}>\n' for h in sysh), capture_output=True, text=True)
    for k, v in defs(r.stdout).items(): ds.setdefault(k, []).extend(('<system>', b) for b in v)
    def holds(m, seen, d):
        for p, b in ds.get(m, []):
            w = why(b)
            if w: return [m + ' (' + w + ')']
            if d < 6:
                for x in toks(b):
                    if x in ds and x != m and x not in seen:
                        r = holds(x, seen | {m}, d + 1)
                        if r: return [m] + r
        return None
    used = set(toks(re.sub(r'^[ \t]*#(?:[^\n\\]|\\\n|\\.)*', '', files[0][1], flags=re.M))) & set(ds)
    hit = [(m, h, ds[m][0][0]) for m in sorted(used) if (h := holds(m, {m}, 0))]
    print(f"{u.replace(R, '')}: " + ('; '.join(' -> '.join(h) + ' [' + p.replace(R, '') + ']' for _, h, p in hit) or 'none'))
    for m, h, p in hit: allm.setdefault((p.replace(R, ''), h[-1]), set()).add(u.replace(R, ''))
print('\n-- the macros to change')
for (p, h), us in sorted(allm.items()): print(f'{p}: {h}: {len(us)} units')
