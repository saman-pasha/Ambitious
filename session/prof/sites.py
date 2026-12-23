#!/usr/bin/env python3
"""sites.py COPY GOAL/ARITY [MICROSECONDS] -- a private copy of cicilang (from $SRC) in which every call of the deterministic builtin GOAL is timed by the
place it is called at; the calls that take longer than MICROSECONDS (default 4) are added up: `dbg: note: PROF seconds calls file:line'"""
import sys, os, shutil, glob, re
S = '/tmp/claude-0/s/892025117140/scratchpad'; copy = sys.argv[1]; name, ar = sys.argv[2].rsplit('/', 1); ar = int(ar); lim = float(sys.argv[3]) if len(sys.argv) > 3 else 4
src = os.environ.get('SRC', S + '/cicilang-fast'); sys.path.insert(0, S + '/prof')
wt = open(S + '/prof/wrap.py').read(); ns = {}; exec(wt[wt.index('def blank'):wt.index('done = set()')], ns); blank = ns['blank']
if not os.path.isdir(copy):
    os.makedirs(copy); shutil.copytree(src + '/bin', copy + '/bin'); shutil.copytree(src + '/module', copy + '/module')
if os.path.isdir(copy + '/library'): shutil.rmtree(copy + '/library')
shutil.copytree(src + '/library', copy + '/library')
n = 0; A = ', '.join('A%d' % i for i in range(ar))
for f in sorted(glob.glob(copy + '/library/ccl_*.pl')):
    t = open(f, encoding='utf-8', errors='surrogateescape').read(); b = blank(t); out = []; at = 0; base = os.path.basename(f)[4:-3]; k = 0
    for m in re.finditer(r'(?<![A-Za-z0-9_])' + name + r'\(', b):
        ls = b.rfind('\n', 0, m.start()) + 1
        if m.start() == ls: continue
        line = b.count('\n', 0, m.start()) + 1
        out.append(t[at:m.start()]); out.append("prs_call('%s:%d', " % (base, line)); at = m.end(); k += 1
    n += k; out.append(t[at:]); t2 = ''.join(out)
    if k:
        t2 += "\nprs_call(PrsK, %s) :- T0 is cputime, ( %s(%s) -> T1 is cputime, prs_add(PrsK, T0, T1) ; T1 is cputime, prs_add(PrsK, T0, T1), fail ).\n" % (A, name, A)
        t2 += "prs_add(K, T0, T1) :- D is T1 - T0, ( D < %g -> true ; atom_concat('$prs ', K, KT), ( nb_current(KT, p(A, C)) -> true ; A = 0, C = 0, ( nb_current('$prs_names', Ns) -> true ; Ns = [] ), nb_setval('$prs_names', [K|Ns]) ), A1 is A + D, C1 is C + 1, nb_setval(KT, p(A1, C1)) ).\n" % (lim * 1e-6)
    if f.endswith('ccl_driver.pl'):
        a = "ccl_drive(Inputs, Options0) :- dr_arch_opts(Options0, Options), once(dr_drive(Inputs, Options))."; assert t2.count(a) == 1
        t2 = t2.replace(a, a[:-1] + ", prs_say.") + """
prs_say :- T is cputime, format(user_error, "dbg: note: PROF ~w total~n", [T]), nb_getval('$prs_names', Ns),
    findall(A-(N-C), ( member(N, Ns), atom_concat('$prs ', N, KT), nb_current(KT, p(A, C)) ), Ps0), keysort(Ps0, Ps1), reverse(Ps1, Ps), findall(A, member(A-_, Ps), As), sum_list(As, Sum), findall(C, member(_-(_-C), Ps), Cs), sum_list(Cs, CSum),
    format(user_error, "dbg: note: PROF ~3f ~w all~n", [Sum, CSum]), forall(member(A-(N-C), Ps), format(user_error, "dbg: note: PROF ~3f ~w ~w~n", [A, C, N])).
"""
    open(f, 'w', encoding='utf-8', errors='surrogateescape').write(t2)
print(n, 'places')
