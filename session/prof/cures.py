#!/usr/bin/env python3
"""cures.py FROM TO -- the private copy TO of the compiler: FROM (cicilang-body: findings 45, 47 and the body's lines in pieces) with the cures of finding 48"""
import sys, os, re, shutil, glob
S = '/tmp/claude-0/s/892025117140/scratchpad'; src, dst = sys.argv[1], sys.argv[2]
if os.path.isdir(dst): shutil.rmtree(dst)
shutil.copytree(src, dst); T = {}
def rd(f):
    if f not in T: T[f] = open(dst + '/library/' + f, encoding='utf-8', errors='surrogateescape').read()
    return T[f]
def rep(f, a, b, n=1):
    s = rd(f); assert s.count(a) == n, (f, a[:100], s.count(a)); T[f] = s.replace(a, b)
I, R, C, Y = 'ccl_infer.pl', 'ccl_ir.pl', 'ccl_check.pl', 'ccl_syntax.pl'
# ---- the caches
rep(I, """ccl_cached(Cache, Key, Value, Goal) :-
    nb_getval(Cache, C),
    (   memberchk(Key-V0, C) -> Value = V0
    ;   once(Goal), nb_setval(Cache, [Key-Value|C]) ).
""", """ccl_cached(Cache, Key, Value, Goal) :-
    ccl_gen(Cache, G), ccl_term_mark(Key, 3, H, []), atomic_list_concat([Cache|H], K), ( nb_current(K, c(G0, C)), G0 == G -> true ; C = [] ),
    (   memberchk(Key-V0, C) -> Value = V0
    ;   once(Goal), ccl_gen(Cache, G1), ( nb_current(K, c(G2, C1)), G2 == G1 -> true ; C1 = [] ), nb_setval(K, c(G1, [Key-Value|C1])) ).
%% THE GENERATION OF A CACHE, whose answers are each in a global of its own (a name's, a type's): the number that its index
%% holds. An index emptied, `[]' as all that forget it write, takes a new one at its next ask, and what was kept under the
%% old one answers no more. One list of the pairs, or of the names, was scanned at every ask and copied whole at every new one
ccl_gen(IK, G) :- nb_getval(IK, G0), ( G0 == [] -> ( nb_current('$ccl_gens', N) -> true ; N = 0 ), G is N + 1, nb_setval('$ccl_gens', G), nb_setval(IK, G) ; G = G0 ).
%% what a type term is told by in its bucket's name: its shape down to its base's word or tag, and a function's first parameters
ccl_term_mark(T, _, ['|v'|M], M) :- var(T), !.
ccl_term_mark(ptr(_, T), D, ['|*'|M], M1) :- !, ccl_term_mark(T, D, M, M1).
ccl_term_mark(arr(N, T), D, ['|[', N1|M], M1) :- !, ( atomic(N) -> N1 = N ; N1 = x ), ccl_term_mark(T, D, M, M1).
ccl_term_mark(base(_, S), _, ['|'|M], M1) :- is_list(S), !, ccl_base_mark(S, 3, M, M1).
ccl_term_mark(fn(R, Ps, _), D, ['|('|M], M1) :- D > 0, is_list(Ps), !, D1 is D - 1, ccl_term_mark(R, D1, M, M2), ccl_params_mark(Ps, 3, D1, M2, M1).
ccl_term_mark(T, _, ['|', F|M], M) :- ( atomic(T) -> F = T ; functor(T, F, _) ).
ccl_base_mark([], _, M, M) :- !.
ccl_base_mark(_, 0, M, M) :- !.
ccl_base_mark([X|Xs], K, [W|M], M1) :- ( atomic(X) -> W = X ; compound(X), arg(1, X, W0), atomic(W0) -> W = W0 ; W = x ), K1 is K - 1, ccl_base_mark(Xs, K1, M, M1).
ccl_params_mark([param(T, _)|Ps], K, D, M, M1) :- K > 0, !, ccl_term_mark(T, D, M, M2), K1 is K - 1, ccl_params_mark(Ps, K1, D, M2, M1).
ccl_params_mark(_, _, _, M, M).
%% A TABLE BY NAME: the entries of one name, the newest first, under a key of its own; its generation is the number P holds
ccl_by_name(P, N, Vs) :- ( atom(N), ccl_gen(P, G), atomic_list_concat([P, ':', N], K), nb_current(K, c(G0, Vs0)), G0 == G -> Vs = Vs0 ; Vs = [] ).
ccl_by_name_put(P, N, Vs) :- ccl_gen(P, G), atomic_list_concat([P, ':', N], K), nb_setval(K, c(G, Vs)).
""")
s = rd(I); a = s.index("ccl_cached_named(Prefix, Name, Value, Goal) :-\n"); b = s.index("%% THE KEY OF A NAME THAT IS NO ATOM (0.254)")
T[I] = s[:a] + """ccl_cached_named(Prefix, Name, Value, Goal) :-
    ccl_cache_index(Prefix, IK), ccl_gen(IK, G), ccl_cache_key(Prefix, Name, K),
    (   nb_current(K, c(G0, V0)), G0 == G -> V0 \\== '$ccl_miss', Value = V0          % '$ccl_recheck', which a declaration writes over it, is no pair and is asked again
    ;   atom(Name), var(Value), ccl_caches_misses(Prefix)
    ->  (   call(Goal) -> ccl_gen(IK, G1), nb_setval(K, c(G1, Value))
        ;   ccl_gen(IK, G1), nb_setval(K, c(G1, '$ccl_miss')), fail )
    ;   once(Goal), ccl_gen(IK, G1), nb_setval(K, c(G1, Value)) ).   % one answer, as a hit gives (0.178)
""" + s[b:]
rep(I, "ccl_cache_index(Prefix, IK) :- atom_concat('$ccl_cidx', Prefix, IK).\n", ''.join("ccl_cache_index('%s', '$ccl_cidx%s') :- !.\n" % (p, p) for p in ['$ccl_r:', '$ccl_g:', '$ccl_td:', '$ccl_tag:', '$ccl_ts:', '$ck_oa:', '$ccl_asm:', '$ccl_sumload:']) + "ccl_cache_index(Prefix, IK) :- atom_concat('$ccl_cidx', Prefix, IK).\n")
# ---- the enumerators' and the instances' lists: every write gives a new generation to what is kept of them by name
for f in sorted(glob.glob(dst + '/library/ccl_*.pl')):
    f = os.path.basename(f); s = rd(f); s = s.replace("nb_setval('$ccl_enums', ", "ccl_enums_put(").replace("nb_setval('$ccl_instances', ", "ccl_instances_put("); T[f] = s
rep(I, "ccl_enum_value(N, V) :- nb_getval('$ccl_enums', L), memberchk(N-V, L).\n", """ccl_enum_value(N, V) :- atom(N), var(V), !, ccl_gen('$ccl_enum_gen', G), atom_concat('$ccl_ev:', N, K),
    (   nb_current(K, c(G0, V0)), G0 == G -> V0 \\== '$ccl_miss', V = V0
    ;   nb_getval('$ccl_enums', L), ( memberchk(N-V1, L) -> nb_setval(K, c(G, V1)), V = V1 ; nb_setval(K, c(G, '$ccl_miss')), fail ) ).
ccl_enum_value(N, V) :- nb_getval('$ccl_enums', L), memberchk(N-V, L).
ccl_enums_put(L) :- nb_setval('$ccl_enums', L), nb_setval('$ccl_enum_gen', []).
ccl_instances_put(L) :- nb_setval('$ccl_instances', L), nb_setval('$ccl_inst_gen', []).
%% an answer that the instances alone decide, kept under the key K until one is made: G gives V, or fails
ccl_by_instances(K, V, G) :- ccl_gen('$ccl_inst_gen', Gn), ( nb_current(K, c(G0, V0)), G0 == Gn -> V0 \\== '$ccl_miss', V = V0 ; once(G) -> nb_setval(K, c(Gn, V)) ; nb_setval(K, c(Gn, '$ccl_miss')), fail ).
%% ... an enumerator's enum, by its name (ccl_enumerator_tag/3 of the whole list)
ccl_enum_tag_of(N, Tag) :- atom(N), ccl_gen('$ccl_enum_gen', G), atom_concat('$ccl_et:', N, K),
    (   nb_current(K, c(G0, T0)), G0 == G -> T0 \\== '$ccl_miss', Tag = T0
    ;   nb_getval('$ccl_enums', L), ( ccl_enumerator_tag(N, L, T1) -> nb_setval(K, c(G, T1)), Tag = T1 ; nb_setval(K, c(G, '$ccl_miss')), fail ) ).
""")
rep(I, "ccl_scoped_enumerator(N) :- atom(N), nb_getval('$ccl_enums', L), ccl_enumerator_tag(N, L, Tag), ccl_scoped_enum(Tag).", "ccl_scoped_enumerator(N) :- atom(N), ccl_enum_tag_of(N, Tag), ccl_scoped_enum(Tag).")
rep(R, "ir_enum_of(id(N), _, Tag) :- atom(N), nb_current('$ccl_enums', L), ccl_enumerator_tag(N, L, Tag), atom(Tag), Tag \\== anon.", "ir_enum_of(id(N), _, Tag) :- atom(N), ccl_enum_tag_of(N, Tag), atom(Tag), Tag \\== anon.")
rep(R, "ir_enum_side(id(N), K, S) :- atom(N), nb_current('$ccl_enums', L), ccl_enumerator_tag(N, L, Tag), atom(Tag), Tag \\== anon, !,", "ir_enum_side(id(N), K, S) :- atom(N), ccl_enum_tag_of(N, Tag), atom(Tag), Tag \\== anon, !,")
# the two generations exist from the start
rep(Y, "    nb_setval('$ccl_laycache', []), nb_setval('$ccl_esubcache', []), nb_setval('$ir_tcache', []), nb_setval('$ir_abicache', []).", "    nb_setval('$ccl_laycache', []), nb_setval('$ccl_esubcache', []), nb_setval('$ir_tcache', []), nb_setval('$ir_abicache', []).")
# ---- the instances
rep(C, "ck_ccl_borrowing_fn(F, N) :- atom(F), nb_current('$ccl_instances', Is), member(borrows(N), Is), atom_concat(N, '_', P), sub_atom(F, 0, _, _, P), !.\n",
"""ck_ccl_borrowing_fn(F, N) :- atom(F), nb_current('$ccl_instances', Is), Is \\== [], ( var(N) -> atom_concat('$ck_bf:', F, K), ccl_by_instances(K, N, ck_ccl_borrowing_fn_(F, N, Is)) ; ck_ccl_borrowing_fn_(F, N, Is) ), !.
ck_ccl_borrowing_fn_(F, N, Is) :- member(borrows(N), Is), atom_concat(N, '_', P), sub_atom(F, 0, _, _, P), !.
""")
rep(C, "ck_trusted_fn(Name) :- atom(Name), nb_current('$ccl_instances', Is), member(trusted(N), Is), atom_concat(N, '_', P), sub_atom(Name, 0, _, _, P), !.",
"ck_trusted_fn(Name) :- atom(Name), nb_current('$ccl_instances', Is), Is \\== [], atom_concat('$ck_tf:', Name, K), ccl_by_instances(K, _, ( member(trusted(N), Is), atom_concat(N, '_', P), sub_atom(Name, 0, _, _, P) )), !.")
rep(C, "ck_view_type(T) :- nb_current('$ccl_instances', Is), memberchk(view(_), Is), ", "ck_view_type(T) :- nb_current('$ccl_instances', Is), Is \\== [], ccl_by_instances('$ck_any_view', _, memberchk(view(_), Is)), ")
rep(Y, "ccl_inst_any_drop :- nb_current('$ccl_instances', Is), member(inst(_, _, _, D), Is), D \\== none, !.", "ccl_inst_any_drop :- nb_current('$ccl_instances', Is), Is \\== [], ccl_by_instances('$ccl_any_drop', _, ( member(inst(_, _, _, D), Is), D \\== none )), !.")
rep(Y, """    member(inst(M, _, _, _), Is), atom_concat(pointer_, M, C), memberchk(macro(C, _, 0), Ms), !.
""", """    Is \\== [], ccl_by_instances('$ccl_inst_names', IMs, ( findall(M0, member(inst(M0, _, _, _), Is), IMs0), sort(IMs0, IMs) )), member(M, IMs), atom_concat(pointer_, M, C), memberchk(macro(C, _, 0), Ms), !.   % each macro once, not each instance
""")
# ---- the check's owners: a frame that holds no borrow of the owner stays as it is
rep(C, "ck_dangle_frames([fr(Os, D)|T], P, [fr(Os1, D)|T1]) :- ck_dangle_owners(Os, P, Os1), ck_dangle_frames(T, P, T1).", "ck_dangle_frames([fr(Os, D)|T], P, [fr(Os1, D)|T1]) :- ( \\+ memberchk(_-borrow(P), Os), \\+ memberchk(_-mixed(P), Os) -> Os1 = Os ; ck_dangle_owners(Os, P, Os1) ), ck_dangle_frames(T, P, T1).")
# ---- the lowering's tables by name
rep(R, "ir_note_extern(N, T) :- nb_getval('$ir_externs', Es), ( memberchk(N-_, Es) -> true ; nb_setval('$ir_externs', [N-T|Es]) ).\n",
"""ir_note_extern(N, T) :- ( ir_extern_noted(N) -> true ; ccl_by_name_put('$ir_externs', N, [T]), nb_getval('$ir_extern_n', I), atom_concat('$ir_extern#', I, KI), nb_setval(KI, N-T), I1 is I + 1, nb_setval('$ir_extern_n', I1) ).
%% each under its name, and under its number for the module's end, the last one first
ir_extern_noted(N) :- ccl_by_name('$ir_externs', N, [_|_]).
ir_externs(Es) :- nb_getval('$ir_extern_n', N), ir_externs_(N, Es).
ir_externs_(0, []) :- !.
ir_externs_(N, [E|Es]) :- N1 is N - 1, atom_concat('$ir_extern#', N1, K), nb_getval(K, E), ir_externs_(N1, Es).
""")
rep(R, "    nb_setval('$ir_externs', []), nb_setval('$ir_implicit_lib', [])", "    nb_setval('$ir_externs', []), nb_setval('$ir_extern_n', 0), nb_setval('$ir_implicit_lib', [])")
rep(R, "ir_dec_rt_note([F|Fs]) :- nb_getval('$ir_externs', Es),\n    ( memberchk(F-_, Es) -> ", "ir_dec_rt_note([F|Fs]) :-\n    ( ir_extern_noted(F) -> ")
rep(R, "ir_inits_emit, nb_getval('$ir_externs', Es),", "ir_inits_emit, ir_externs(Es),")
rep(R, """ir_fmt_strs_note('$ir_gdecl', Vs, L) :- !, ( nb_current('$ir_gfmt', F0) -> true ; F0 = [] ),
    findall(N-f(T, Cs, L, global), ( member(var(N, T, I), Vs), atom(N), ir_fmt_init_str(I, Cs) ), New), append(New, F0, F1), nb_setval('$ir_gfmt', F1).
""", """ir_fmt_strs_note('$ir_gdecl', Vs, L) :- !, forall(( member(var(N, T, I), Vs), atom(N), ir_fmt_init_str(I, Cs) ), ( ccl_by_name('$ir_gfmt', N, Fs), ccl_by_name_put('$ir_gfmt', N, [f(T, Cs, L, global)|Fs]) )).
""")
rep(R, "nb_current('$ir_gfmt', Fs), memberchk(X-f(T, Cs, DL, _), Fs) ),", "ccl_by_name('$ir_gfmt', X, Fs), memberchk(f(T, Cs, DL, _), Fs) ),")
rep(R, "nb_current('$ir_seen_fns', Ss), findall(P-V, member(s(N, fn(_, P, V), _, _), Ss), Es)", "ccl_by_name('$ir_seen_fns', N, Ss), findall(P-V, member(s(N, fn(_, P, V), _, _), Ss), Es)")
rep(R, "    ( nb_current('$ir_seen_fns', Ss) -> true ; Ss = [] ),\n", "    ccl_by_name('$ir_seen_fns', Name, Ss),\n")
rep(R, "nb_setval('$ir_seen_fns', [s(Name, T, FL, Kind)|Ss]).", "ccl_by_name_put('$ir_seen_fns', Name, [s(Name, T, FL, Kind)|Ss]).")
s = rd(R); a = s.index("    ( nb_current('$ir_gcobj', O0) -> true ; O0 = [] ), append(New, O0, O1), nb_setval('$ir_gcobj', O1)."); ls = s.rfind('\n', 0, s.rfind('\n', 0, a)) + 1; print(s[ls:a + 110])

# ==== the second round
# ---- a term's parts by arg/3, not by a list of its arguments made at each node
rep(C, "ck_sub_term(X, T) :- compound(T), T =.. [_|As], member(A, As), ck_sub_term(X, A).", "ck_sub_term(X, T) :- compound(T), arg(_, T, A), ck_sub_term(X, A).")
# ---- the keys under a base: one test of the base's name for each key, the separator's after it
rep(C, """    atom_concat(Base, '.', P1), atom_concat(Base, '->', P2),
    findall(K-S, ( member(fr(Os, _), Frs), member(K-S, Os), atom(K), ( sub_atom(K, 0, _, _, P1) ; sub_atom(K, 0, _, _, P2) ) ), Ps0),
""", """    findall(K-S, ( member(fr(Os, _), Frs), member(K-S, Os), atom(K), atom_concat(Base, K1, K), ( sub_atom(K1, 0, _, _, '.') -> true ; sub_atom(K1, 0, _, _, '->') ) ), Ps0),
""")
# ---- the constexpr objects of a file that says no constexpr
rep('ccl_driver.pl', "    findall(N-Init, ( append(Pre, [tok(kw, K, _), tok(id, N, _), tok(p, '=', _)|R], Ts), dr_scalar_kw(K), dr_constexpr_decl(Pre), dr_init_toks(R, 0, Init) ), Ps),\n",
"    ( memberchk(tok(_, constexpr, _), Ts) -> findall(N-Init, ( append(Pre, [tok(kw, K, _), tok(id, N, _), tok(p, '=', _)|R], Ts), dr_scalar_kw(K), dr_constexpr_decl(Pre), dr_init_toks(R, 0, Init) ), Ps) ; Ps = [] ),   % each scalar's declaration reversed the file's tokens before it\n")
# ---- no IR remembered where the store is this process's own
rep('ccl_driver.pl', "dr_ir(F, AST, IR) :-\n    dr_ir_ready, dr_ir_sig(F, AST, Sig), ccl_kb_name(F, N),", """dr_ir(F, AST, IR) :- catch(os_env('CICILANG_NO_STORE', V), _, fail), V \\\\== '', !, dr_ir_ready,   % the launcher's word: the store ends with this process, so nothing would be served from it
    dr_say(['check and lower ', F]), ccl_ir_units([AST], IR).
dr_ir(F, AST, IR) :-
    dr_ir_ready, dr_ir_sig(F, AST, Sig), ccl_kb_name(F, N),""")
b = open(dst + '/bin/cicilang').read(); l = [x for x in b.split('\n') if x.startswith('[ -n "$tgt" ] && store="--local"')]; assert len(l) == 1
b = b.replace(l[0], l[0] + '\nif [ "$store" = "--local" ]; then CICILANG_NO_STORE=1; else CICILANG_NO_STORE=; fi; export CICILANG_NO_STORE   # no IR is remembered for a later run'); open(dst + '/bin/cicilang', 'w').write(b)
# ---- the names a header defines, looked for in its items at one walk
rep('ccl_include.pl', "    ;   member(define(N), Ds), \\+ ccl_hdr_guard(Ds, N), ccl_items_name(Is, N) -> true\n    ;   ccl_nested_defines(Path, Ns), member(N, Ns), ccl_items_name(Is, N) -> true ",
"    ;   ( ccl_hdr_guard(Ds, G0) -> true ; G0 = [] ), findall(N, ( member(define(N), Ds), N \\== G0 ), Ns1), Ns1 \\== [], ccl_items_any(Is, Ns1) -> true\n    ;   ccl_nested_defines(Path, Ns), Ns \\== [], ccl_items_any(Is, Ns) -> true ")
rep('ccl_include.pl', "    ;   nb_current('$pp_ftm', F), member(N-user(_, _), F), ccl_items_name(Is, N) ), !.", "    ;   nb_current('$pp_ftm', F), findall(N, member(N-user(_, _), F), Ns2), Ns2 \\== [], ccl_items_any(Is, Ns2) ), !.")
rep('ccl_include.pl', "ccl_items_name(Is, N) :- member(I, Is), ccl_item_name(I, N), !.\n", """%% some name of a list in the items, each atom of theirs asked of the list: a walk for each name was the names times the items
ccl_items_any([I|Is], Ns) :- ( ccl_item_any(I, Ns) -> true ; ccl_items_any(Is, Ns) ).
ccl_item_any(include(_, _, file(P, _, U)), Ns) :- !, ccl_own_header(P), ( U = unit(Js) ; U = partial(unit(Js), _, _) ), ccl_items_any(Js, Ns).
ccl_item_any(include(_, _, _), _) :- !, fail.
ccl_item_any(directive(_, _), _) :- !, fail.
ccl_item_any(I, Ns) :- ccl_term_any(I, Ns).
ccl_term_any(T, Ns) :- atom(T), !, memberchk(T, Ns).
ccl_term_any(T, Ns) :- compound(T), arg(_, T, X), ccl_term_any(X, Ns), !.
ccl_items_name(Is, N) :- member(I, Is), ccl_item_name(I, N), !.
""")
# ---- a typedef's type at its first test
rep(I, "ccl_resolve_type(base(Q, S), T) :- !, ccl_resolve_base(S, Q, T).\n", """ccl_resolve_type(base(Q, [typedef(N)]), T) :- atom(N), atom_concat('$ccl_r:', N, K), nb_current(K, c(G, T1)), nb_getval('$ccl_cidx$ccl_r:', G0), G0 == G, T1 \\== '$ccl_miss', !, ccl_add_quals(Q, T1, T).   % kept already (ccl_cached_named/4)
ccl_resolve_type(base(Q, S), T) :- !, ccl_resolve_base(S, Q, T).
""")
# ---- an enumerator's type by its name, and an enum's reach by its enumerators
rep(I, "atom(N), nb_getval('$ccl_enums', L), memberchk(N-_, L) -> ccl_enumerator_type(N, L, T) ; ccl_func_name(N)", "atom(N), ccl_enum_value(N, _) -> ccl_enumerator_type_of(N, T) ; ccl_func_name(N)")
rep(I, "ccl_enum_past_int(Ms) :- member(enumerator(N, _), Ms), ", """ccl_enumerator_type_of(N, T) :- ccl_lang(c), var(T), !, ccl_gen('$ccl_enum_gen', G), ccl_gen('$ccl_cidx$ccl_tag:', Gt), atom_concat('$ccl_ety:', N, K),
    ( nb_current(K, c(G0, G1, T0)), G0 == G, G1 == Gt -> T = T0 ; nb_getval('$ccl_enums', L), once(ccl_enumerator_type(N, L, T)), nb_setval(K, c(G, Gt, T)) ).   % kept while neither the enumerators nor the tags change
ccl_enumerator_type_of(N, T) :- nb_getval('$ccl_enums', L), ccl_enumerator_type(N, L, T).
ccl_enum_past_int(Ms) :- Ms = [enumerator(N, _)|_], atom(N), !, ccl_gen('$ccl_enum_gen', G), atom_concat('$ccl_ep:', N, K),
    ( nb_current(K, c(G0, Ms0, R)), G0 == G, Ms0 == Ms -> R == yes ; ccl_enum_past_int_(Ms) -> nb_setval(K, c(G, Ms, yes)) ; nb_setval(K, c(G, Ms, no)), fail ).
ccl_enum_past_int(Ms) :- ccl_enum_past_int_(Ms).
ccl_enum_past_int_(Ms) :- member(enumerator(N, _), Ms), """)
# ---- the instances by the tag of a type, by a function's name
rep(I, "%% ... an enumerator's enum, by its name (ccl_enumerator_tag/3 of the whole list)\n", """%% ... and one that the instances and the types' tables decide
ccl_by_types(K, V, G) :- ccl_gen('$ccl_inst_gen', Gn), ccl_gen('$ccl_cidx$ccl_r:', Gr), ( nb_current(K, c(G0, G1, V0)), G0 == Gn, G1 == Gr -> V0 \\== '$ccl_miss', V = V0 ; once(G) -> nb_setval(K, c(Gn, Gr, V)) ; nb_setval(K, c(Gn, Gr, '$ccl_miss')), fail ).
%% ... an enumerator's enum, by its name (ccl_enumerator_tag/3 of the whole list)
""")
rep(Y, """ccl_iop_inst_type(T, N) :- catch(ccl_resolve_type(T, R), _, fail), R = base(_, [struct(Tag, _)]), atom(Tag), nb_getval('$ccl_instances', Is),
    member(""", """ccl_iop_inst_type(T, N) :- catch(ccl_resolve_type(T, R), _, fail), R = base(_, [struct(Tag, _)]), atom(Tag), nb_getval('$ccl_instances', Is), Is \\== [],
    (   var(N) -> atom_concat('$ccl_itn:', Tag, K), ccl_by_types(K, N, ccl_iop_inst_of(Is, Tag, N)) ; ccl_iop_inst_of(Is, Tag, N) ), !.
ccl_iop_inst_of(Is, Tag, N) :- member(""")
rep(Y, """    catch(ccl_resolve_type(T, R), _, fail), R = base(_, [struct(Tag, _)]), atom(Tag),
    member(inst(_, _, IT, D), Is), D \\== none, catch(ccl_resolve_type(IT, IR), _, fail), IR = base(_, [struct(Tag2, _)]), Tag2 == Tag, !.
""", """    catch(ccl_resolve_type(T, R), _, fail), R = base(_, [struct(Tag, _)]), atom(Tag),
    (   var(D) -> atom_concat('$ccl_itd:', Tag, K), ccl_by_types(K, D, ccl_inst_drop_in(Is, Tag, D)) ; ccl_inst_drop_in(Is, Tag, D) ), !.
ccl_inst_drop_in(Is, Tag, D) :- member(inst(_, _, IT, D), Is), D \\== none, catch(ccl_resolve_type(IT, IR), _, fail), IR = base(_, [struct(Tag2, _)]), Tag2 == Tag, !.
""")
rep(Y, "ccl_inst_fn_name(Name) :- atom(Name), nb_current('$ccl_instances', Is), member(inst(_, _, T, _), Is), ccl_inst_type_name(T, TN), atom_concat(TN, '__', P), sub_atom(Name, 0, _, _, P), !.",
"ccl_inst_fn_name(Name) :- atom(Name), nb_current('$ccl_instances', Is), Is \\== [], atom_concat('$ccl_ifn:', Name, K), ccl_by_instances(K, _, ( member(inst(_, _, T, _), Is), ccl_inst_type_name(T, TN), atom_concat(TN, '__', P), sub_atom(Name, 0, _, _, P) )), !.")
rep(Y, """ccl_iop_inst_named(N) :- nb_current('$ccl_instances', Is), \\+ nb_current('$ccl_lib_unit', yes),
    member(inst(_, _, IT, _), Is), ccl_inst_type_name(IT, N0), N0 == N, !.
""", """ccl_iop_inst_named(N) :- nb_current('$ccl_instances', Is), \\+ nb_current('$ccl_lib_unit', yes), Is \\== [],
    (   atom(N) -> atom_concat('$ccl_inn:', N, K), ccl_by_instances(K, _, ( member(inst(_, _, IT, _), Is), ccl_inst_type_name(IT, N0), N0 == N ))
    ;   member(inst(_, _, IT, _), Is), ccl_inst_type_name(IT, N0), N0 == N ), !.
""")
rep(Y, """ccl_inst_ensure(F) :- atom(F), nb_current('$ccl_instances', Is), Is = [_|_], \\+ nb_current('$ccl_lib_unit', yes), memberchk(fn(F), Is), !,
    ccl_inst_touch.
ccl_inst_ensure(F) :- atom(F), nb_current('$ccl_instances', Is), Is = [_|_], \\+ nb_current('$ccl_lib_unit', yes),
    \\+ memberchk(nofn(F), Is),
    findall(M-As-Name, ( member(inst(M, As, T, _), Is), ccl_inst_type_name(T, TN), atom_concat(TN, '_', Pre), atom_concat(Pre, Name, F), Name \\== '' ), Cs), Cs \\== [], !,
    (   member(M-As-Name, Cs), ccl_fn_macro(M, P), ccl_inst_fn_make(M, P, As, Name, F) -> ccl_inst_touch
""", """ccl_inst_ensure(F) :- atom(F), nb_current('$ccl_instances', Is), Is = [_|_], \\+ nb_current('$ccl_lib_unit', yes),
    ccl_gen('$ccl_inst_gen', G), atom_concat('$ccl_ine:', F, K), \\+ ( nb_current(K, G0), G0 == G ), !, ccl_inst_ensure_(F, Is, K, G).   % kept: no instance of these has the name
ccl_inst_ensure(_).
ccl_inst_ensure_(F, Is, _, _) :- memberchk(fn(F), Is), !, ccl_inst_touch.
ccl_inst_ensure_(F, Is, _, _) :- memberchk(nofn(F), Is), !.
ccl_inst_ensure_(F, Is, K, G) :-
    findall(M-As-Name, ( member(inst(M, As, T, _), Is), ccl_inst_type_name(T, TN), atom_concat(TN, '_', Pre), atom_concat(Pre, Name, F), Name \\== '' ), Cs),
    (   Cs == [] -> nb_setval(K, G)
    ;   member(M-As-Name, Cs), ccl_fn_macro(M, P), ccl_inst_fn_make(M, P, As, Name, F) -> ccl_inst_touch
""")
rep(Y, """    ;   nb_getval('$ccl_instances', Is1), ccl_instances_put([nofn(F)|Is1]) ).
ccl_inst_ensure(_).
""", """    ;   nb_getval('$ccl_instances', Is1), ccl_instances_put([nofn(F)|Is1]) ).
""")

# ==== the third round
# ---- the tokens that remain counted only for a comma that is noted: the count was the file's length at each expression
rep(Y, "Ns), ( S == none -> P = none ; length(S, P) ), ccl_comma_put(Ns, F, L, P, 0).", "Ns), ( Ns == [] -> true ; ( S == none -> P = none ; length(S, P) ), ccl_comma_put(Ns, F, L, P, 0) ).")
# ---- the program's names each under its own key
rep(Y, "ccl_prog_add(N) :- ( nb_current('$ccl_prog_names', Ns) -> true ; Ns = [] ), ( memberchk(N, Ns) -> true ; nb_setval('$ccl_prog_names', [N|Ns]) ).",
"ccl_prog_add(N) :- ( ccl_prog_has(N) -> true ; ( nb_current('$ccl_prog_names', _) -> true ; nb_setval('$ccl_prog_names', []) ), ccl_gen('$ccl_prog_names', G), atom_concat('$ccl_pn:', N, K), nb_setval(K, G) ).\nccl_prog_has(N) :- atom(N), nb_current('$ccl_prog_names', G), G \\== [], atom_concat('$ccl_pn:', N, K), nb_current(K, G0), G0 == G.   % the generation of the names, ccl_gen/2")
rep(Y, "nb_current('$ccl_prog_names', Ns), memberchk(N, Ns) -> true\n", "ccl_prog_has(N) -> true\n")
rep(Y, "ccl_use_later(macro, N) :- !, nb_current('$ccl_prog_names', Ns), memberchk(N, Ns).", "ccl_use_later(macro, N) :- !, ccl_prog_has(N).")
rep(Y, "ccl_use_later(q([]), N) :- !, nb_current('$ccl_prog_names', Ns), memberchk(N, Ns).", "ccl_use_later(q([]), N) :- !, ccl_prog_has(N).")
# ---- a name noted once
rep('ccl_pp.pl', ";   nb_getval('$pp_sguard_no', Ns), nb_setval('$pp_sguard_no', [N|Ns]) )", ";   nb_getval('$pp_sguard_no', Ns), ( memberchk(N, Ns) -> true ; nb_setval('$pp_sguard_no', [N|Ns]) ) )")
# ---- a plain word's promotion and rank
rep(I, "ccl_promote(T, P) :- ( ccl_resolve_type(T, base(_, S)), memberchk(char32_t, S)", """ccl_promote(base(Q, [W|Ws]), P) :- ccl_plain_promotes(W, Ws, K), !, ( K == int -> P = base([], [int]) ; P = base(Q, [W|Ws]) ).   % the plain words, the commonest, at one try
ccl_promote(T, P) :- ( ccl_resolve_type(T, base(_, S)), memberchk(char32_t, S)""")
rep(I, "%% C++: AN ENUM OF NO FIXED TYPE PROMOTES BY ITS VALUES' BITS", """ccl_plain_promotes(int, [], same).
ccl_plain_promotes(unsigned, [W], K) :- ccl_plain_unsigned(W, K).
ccl_plain_promotes(long, [], same).
ccl_plain_promotes(double, [], same).
ccl_plain_promotes(float, [], same).
ccl_plain_promotes(char, [], int).
ccl_plain_promotes(short, [], int).
ccl_plain_promotes(signed, [char], int).
ccl_plain_promotes('_Bool', [], int).
ccl_plain_unsigned(int, same).
ccl_plain_unsigned(long, same).
ccl_plain_unsigned(char, int).
ccl_plain_unsigned(short, int).
%% C++: AN ENUM OF NO FIXED TYPE PROMOTES BY ITS VALUES' BITS""")
for f, t in T.items(): open(dst + '/library/' + f, 'w', encoding='utf-8', errors='surrogateescape').write(t)
