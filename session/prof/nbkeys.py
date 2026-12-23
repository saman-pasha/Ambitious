#!/usr/bin/env python3
"""nbkeys.py COPY -- a private copy of cicilang (from cicilang-fast) whose nb_setval/2 calls are timed by key: `dbg: note: PROF seconds calls key' at the end"""
import sys, os, shutil, glob, re
S = '/tmp/claude-0/s/892025117140/scratchpad'; copy = sys.argv[1]; src = S + '/cicilang-fast'
if not os.path.isdir(copy):
    os.makedirs(copy); shutil.copytree(src + '/bin', copy + '/bin'); shutil.copytree(src + '/module', copy + '/module')
if os.path.isdir(copy + '/library'): shutil.rmtree(copy + '/library')
shutil.copytree(src + '/library', copy + '/library')
n = 0
for f in glob.glob(copy + '/library/ccl_*.pl'):
    t = open(f, encoding='utf-8', errors='surrogateescape').read()
    t2, k = re.subn(r'(?<![A-Za-z0-9_])nb_setval\(', 'prn_setval(', t); n += k
    if k:
        t2 += """
prn_setval(K, V) :- T0 is cputime, nb_setval(K, V), T1 is cputime, ( sub_atom(K, B, 1, _, ':') -> sub_atom(K, 0, B, _, K1) ; sub_atom(K, B, 1, _, ' ') -> sub_atom(K, 0, B, _, K1) ; K1 = K ), atom_concat('$prn ', K1, KT),
    ( nb_current(KT, p(A, C)) -> true ; A = 0, C = 0, ( nb_current('$prn_names', Ns) -> true ; Ns = [] ), nb_setval('$prn_names', [K1|Ns]) ), A1 is A + T1 - T0, C1 is C + 1, nb_setval(KT, p(A1, C1)).
"""
    if f.endswith('ccl_driver.pl'):
        a = "ccl_drive(Inputs, Options0) :- dr_arch_opts(Options0, Options), once(dr_drive(Inputs, Options))."
        assert t2.count(a) == 1
        t2 = t2.replace(a, a[:-1] + ", prn_say.") + """
prn_say :- T is cputime, format(user_error, "dbg: note: PROF ~w total~n", [T]), nb_getval('$prn_names', Ns),
    findall(A-(N-C), ( member(N, Ns), atom_concat('$prn ', N, KT), nb_current(KT, p(A, C)) ), Ps0), keysort(Ps0, Ps1), reverse(Ps1, Ps), findall(A, member(A-_, Ps), As), sum_list(As, Sum), findall(C, member(_-(_-C), Ps), Cs), sum_list(Cs, CSum),
    format(user_error, "dbg: note: PROF ~3f ~w all nb_setval~n", [Sum, CSum]), forall(member(A-(N-C), Ps), format(user_error, "dbg: note: PROF ~3f ~w ~w~n", [A, C, N])).
"""
    open(f, 'w', encoding='utf-8', errors='surrogateescape').write(t2)
print(n, 'calls timed')
