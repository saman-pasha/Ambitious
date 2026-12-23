#!/usr/bin/env python3
"""callers.py FROM TO NAME... -- a copy of the compiler at TO in which each written call of NAME is counted by its place; the table is written to $CALLERS at the end"""
import sys, os, re, shutil, glob, json
src, dst, names = sys.argv[1], sys.argv[2], sys.argv[3:]
if os.path.isdir(dst): shutil.rmtree(dst)
shutil.copytree(src, dst); K = 0; sites = {}
for f in sorted(glob.glob(dst + '/library/ccl_*.pl')):
    t = open(f, encoding='utf-8', errors='surrogateescape').read(); out = []; ch = False
    if ':- use_module' not in t and ':- module' not in t and 'ccl_' not in os.path.basename(f): continue
    for ln, l in enumerate(t.split('\n'), 1):
        if not l.startswith('%'):
            for n in names:
                def sub(m):
                    global K
                    if m.start() == 0: return m.group(0)          # a head
                    K += 1; sites[K] = '%s:%d %s' % (os.path.basename(f), ln, l[max(0, m.start() - 60):m.start() + 50]); return '%s__c(%d, ' % (n, K)
                l2 = re.sub(r'(?<![A-Za-z0-9_\'$])' + re.escape(n) + r'\((?!\*)', sub, l)
                if l2 != l: ch = True; l = l2
        out.append(l)
    t = '\n'.join(out)
    if os.path.basename(f) == 'ccl_infer.pl':
        for n in names:
            pass
        t += ''.join("\n%s__c(K, A, B) :- cnt__(K), %s(A, B).\n%s__c(K, A, B, C) :- cnt__(K), %s(A, B, C).\n" % (n, n, n, n) for n in names) + """
cnt__(K) :- atom_concat('$cnt', K, G), ( nb_current(G, N) -> true ; N = 0 ), N1 is N + 1, nb_setval(G, N1), ( nb_current('$cntall', M) -> true ; M = 0 ), M1 is M + 1, nb_setval('$cntall', M1), ( M1 mod 50000 =:= 0 -> cnt_dump__ ; true ).
cnt_dump__ :- os_env('CALLERS', P), open(P, write, S), forall(( between(1, %d, K), atom_concat('$cnt', K, G), nb_current(G, N) ), ( write(S, K), write(S, ' '), write(S, N), nl(S) )), close(S).
""" % K
        ch = True
    if ch: open(f, 'w', encoding='utf-8', errors='surrogateescape').write(t)
# the count is known only now
f = dst + '/library/ccl_infer.pl'; t = open(f, encoding='utf-8', errors='surrogateescape').read(); t = re.sub(r'between\(1, \d+, K\), atom_concat\(\'\$cnt\'', "between(1, %d, K), atom_concat('$cnt'" % K, t); open(f, 'w', encoding='utf-8', errors='surrogateescape').write(t)
json.dump(sites, open(dst + '/sites.json', 'w')); print(K, 'places')
