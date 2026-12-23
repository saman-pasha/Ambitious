#!/usr/bin/env python3
"""wrap.py COPY NAME/ARITY... -- in the private copy of cicilang at COPY (its library made anew from cicilang-fast), each named predicate gets a
timing wrapper: calls, inclusive CPU seconds (the outermost call's alone), printed when the driver ends as `dbg: note: PROF ...' lines"""
import re, sys, os, shutil, glob
S = '/tmp/claude-0/s/892025117140/scratchpad'
copy = sys.argv[1]; each = {}
for a in sys.argv[2:]:
    if '@' in a: b, k = a.split('@'); n, r = b.rsplit('/', 1); each[(n, int(r))] = int(k)
want = [tuple(a.split('@')[0].rsplit('/', 1)) for a in sys.argv[2:]]; want = [(n, int(k)) for n, k in want]
src = os.environ.get('SRC', S + '/cicilang-fast')
if not os.path.isdir(copy):
    os.makedirs(copy); shutil.copytree(src + '/bin', copy + '/bin'); shutil.copytree(src + '/module', copy + '/module')
if os.path.isdir(copy + '/library'): shutil.rmtree(copy + '/library')
shutil.copytree(src + '/library', copy + '/library')
def blank(t):
    """text of the same length with quoted parts, comments and 0'c blanked"""
    o = list(t); i = 0; n = len(t)
    while i < n:
        c = t[i]
        if c == '0' and i + 2 < n and t[i + 1] == "'" and not (i and (t[i - 1].isalnum() or t[i - 1] == '_')):
            j = i + 2
            if t[j] == '\\': j += 1
            elif t[j] == "'" and j + 1 < n and t[j + 1] == "'": j += 1
            for k in range(i, min(j + 1, n)): o[k] = '0'
            i = j + 1; continue
        if c == '%':
            j = t.find('\n', i); j = n if j < 0 else j
            for k in range(i, j): o[k] = ' '
            i = j; continue
        if c == '/' and t.startswith('/*', i):
            j = t.find('*/', i + 2); j = n if j < 0 else j + 2
            for k in range(i, j):
                if o[k] != '\n': o[k] = ' '
            i = j; continue
        if c in '\'"`':
            j = i + 1
            while j < n:
                if t[j] == '\\': j += 2; continue
                if t[j] == c:
                    if j + 1 < n and t[j + 1] == c: j += 2; continue
                    break
                j += 1
            for k in range(i, min(j + 1, n)):
                if o[k] != '\n': o[k] = 'q'
            i = j + 1; continue
        i += 1
    return ''.join(o)
def arity(b, p):
    """arity of the head whose name ends at p in the blanked text"""
    if p >= len(b) or b[p] != '(': return 0
    d = 0; k = 1
    for i in range(p, len(b)):
        c = b[i]
        if c in '([{': d += 1
        elif c in ')]}':
            d -= 1
            if d == 0: return k
        elif c == ',' and d == 1: k += 1
    return -1
done = set()
for f in sorted(glob.glob(copy + '/library/*.pl')):
    t = open(f, encoding='utf-8', errors='surrogateescape').read()
    names = {n for n, k in want}
    if not any(re.search('^' + re.escape(n) + r'\b', t, re.M) for n in names): continue
    b = blank(t); out = []; pos = 0; hit = {}
    for m in re.finditer(r'^([a-z][A-Za-z0-9_]*)', b, re.M):
        n = m.group(1)
        if n not in names: continue
        k = arity(b, m.end())
        if (n, k) not in want: continue
        out.append(t[pos:m.start()]); out.append(n + '__o'); pos = m.end(); hit[(n, k)] = hit.get((n, k), 0) + 1
    if not hit: continue
    out.append(t[pos:]); t2 = ''.join(out)
    t2 += '\n'
    for (n, k), c in hit.items():
        A = ', '.join('A%d' % i for i in range(1, k + 1)); a = '(' + A + ')' if k else ''
        say = "arg(1, T, TT0), ( TT0 == done -> true ; TT1 is cputime - TT0, format(user_error, \"dbg: note: CALL ~3f %s ~w~n\", [TT1, A%d]) ), " % (n, each[(n, k)]) if (n, k) in each else ''
        t2 += "%s%s :- prf_in('%s/%d', T), ( %s__o%s *-> %sprf_out('%s/%d', T) ; prf_out('%s/%d', T), fail ).\n" % (n, a, n, k, n, a, say, n, k, n, k)
        done.add((n, k)); print('%s/%d: %d clauses in %s' % (n, k, c, os.path.basename(f)))
    t2 += """prf_in(N, t(T, D)) :- ( nb_current('$prf_d', X0) -> true ; X0 = [] ), atom_concat('$prf_d ', N, KD), ( nb_current(KD, D0) -> true ; D0 = 0 ), D is D0 + 1, nb_setval(KD, D),
    ( X0 == [] -> nb_setval('$prf_d', x) ; true ), T is cputime.
prf_out(N, T) :- arg(1, T, T0), ( T0 == done -> true ; arg(2, T, D), T1 is cputime, atom_concat('$prf_d ', N, KD), D0 is D - 1, nb_setval(KD, D0),
    atom_concat('$prf_t ', N, KT), ( nb_current(KT, p(A, C)) -> true ; A = 0, C = 0, ( nb_current('$prf_names', Ns) -> true ; Ns = [] ), nb_setval('$prf_names', [N|Ns]) ),
    C1 is C + 1, ( D =:= 1 -> A1 is A + T1 - T0 ; A1 = A ), nb_setval(KT, p(A1, C1)), nb_setarg(1, T, done) ).
"""
    open(f, 'w', encoding='utf-8', errors='surrogateescape').write(t2)
miss = [w for w in want if w not in done]
if miss: print('NOT FOUND:', miss)
# the table, printed where the driver ends
f = copy + '/library/ccl_driver.pl'; t = open(f, encoding='utf-8', errors='surrogateescape').read()
a = "ccl_drive(Inputs, Options0) :- dr_arch_opts(Options0, Options), once(dr_drive(Inputs, Options))."
assert t.count(a) == 1
t = t.replace(a, "ccl_drive(Inputs, Options0) :- dr_arch_opts(Options0, Options), once(dr_drive(Inputs, Options)), prf_say.") + """
prf_say :- T is cputime, format(user_error, "dbg: note: PROF ~w total~n", [T]), ( nb_current('$prf_names', Ns) -> true ; Ns = [] ),
    findall(A-(N-C), ( member(N, Ns), atom_concat('$prf_t ', N, KT), nb_current(KT, p(A, C)) ), Ps0), keysort(Ps0, Ps1), reverse(Ps1, Ps),
    forall(member(A-(N-C), Ps), format(user_error, "dbg: note: PROF ~3f ~w ~w~n", [A, C, N])).
"""
open(f, 'w', encoding='utf-8', errors='surrogateescape').write(t)
