"""cures4.py FROM TO [LEAST] -- a copy of the compiler that moves an object of more than LEAST bytes by llvm.memset and llvm.memcpy, as clang does"""
import sys, shutil, os
src, dst = sys.argv[1], sys.argv[2]; least = sys.argv[3] if len(sys.argv) > 3 else '128'
assert not os.path.exists(dst); shutil.copytree(src, dst, symlinks=True)
p = dst + '/library/ccl_ir.pl'; t = open(p, encoding='utf-8', errors='surrogateescape').read()
def rep(a, b, n=1):
    global t
    assert t.count(a) == n, (t.count(a), a[:90]); t = t.replace(a, b)
rep("ir_store_slot(A, _, LL, V) :- ir_ins(['store ', LL, ' ', V, ', ptr ', A]).\n", """ir_store_slot(A, T, LL, V) :- ir_store_object(LL, T, V, A).
%% A LARGE OBJECT MOVES BY ITS BYTES, as clang moves it: LLVM's `llvm.memset' where the value is all zero, its `llvm.memcpy' where it was
%% loaded from a place and only addresses were computed since. One `load' and one `store' of the whole aggregate, LLVM takes apart into a
%% move a scalar: `struct { char s[3800]; } a = *b;' took a minute to compile and made 112 kB of code, clang's 20 ms and 60 bytes
ir_store_object(LL, T, V, A) :- atom(A), atom(V), ir_by_bytes(LL, T, S, Al), ir_store_bytes(V, LL, A, S, Al), !.
ir_store_object(LL, _, V, A) :- ir_ins(['store ', LL, ' ', V, ', ptr ', A]).
ir_by_bytes(LL, T, S, Al) :- atom(LL), sub_atom(LL, 0, 1, _, C), memberchk(C, ['%', '[', '{']), ccl_resolve_type(T, T1), ccl_size_align(T1, S, _), integer(S), S > """ + least + """, ir_type_ll_align(T1, Al).
ir_store_bytes(zeroinitializer, _, A, S, Al) :- !, ir_note_extern('llvm.memset.p0.i64', raw('declare void @llvm.memset.p0.i64(ptr, i8, i64, i1)')),
    ir_ins(['call void @llvm.memset.p0.i64(ptr align ', Al, ' ', A, ', i8 0, i64 ', S, ', i1 false)']).
ir_store_bytes(V, LL, A, S, Al) :- ir_terminated(no), nb_getval('$ir_body', b(_, _, B)), atomic_list_concat(['  ', V, ' = load ', LL, ', ptr '], Pre), ir_loaded_from(B, Pre, P),
    ir_note_extern('llvm.memcpy.p0.p0.i64', raw('declare void @llvm.memcpy.p0.p0.i64(ptr, ptr, i64, i1)')),
    ir_ins(['call void @llvm.memcpy.p0.p0.i64(ptr align ', Al, ' ', A, ', ptr align ', Al, ' ', P, ', i64 ', S, ', i1 false)']).
%% the place that the value was loaded from: its load is the last line, or before the lines that compute where it goes (they write nothing)
ir_loaded_from([L|B], Pre, P) :- ( atom_concat(Pre, R, L) -> ( sub_atom(R, I, _, _, ',') -> sub_atom(R, I, _, 0, D), sub_atom(D, 0, _, _, ', !dbg'), sub_atom(R, 0, I, _, P) ; P = R ) ; ir_place_line(L), ir_loaded_from(B, Pre, P) ).
ir_place_line(L) :- sub_atom(L, 0, 3, _, '  %'), sub_atom(L, I, 3, _, ' = '), !, I1 is I + 3, sub_atom(L, I1, _, 0, Op), ( member(W, ['getelementptr ', 'load ptr, ', 'load i64, ', 'load i32, ', 'sext ', 'zext ', 'add ', 'sub ', 'mul ']), sub_atom(Op, 0, _, _, W) -> true ).
""")
rep("ir_init_zero(Addr, T) :- ( ir_type(T, LL), \\+ sub_atom(LL, 0, _, _, '[0 x') -> ir_ins(['store ', LL, ' zeroinitializer, ptr ', Addr]) ; true ).",
    "ir_init_zero(Addr, T) :- ( ir_type(T, LL), \\+ sub_atom(LL, 0, _, _, '[0 x') -> ir_store_object(LL, T, zeroinitializer, Addr) ; true ).")
rep("ir_inst_drop(T) ), !, ir_ins(['store ', LL, ' zeroinitializer, ptr ', Addr]).", "ir_inst_drop(T) ), !, ir_store_object(LL, T, zeroinitializer, Addr).")
rep("ir_tmp(LL, Tmp), ir_ins(['store ', VL, ' ', V, ', ptr ', Tmp]),   % the value's own type", "ir_tmp(LL, Tmp), ir_store_object(VL, T, V, Tmp),   % the value's own type")
rep("V1 = V0 ), ir_ins(['store ', LL, ' ', V1, ', ptr %agg.result']), ir_run_defers(all)", "V1 = V0 ), ir_store_object(LL, RT, V1, '%agg.result'), ir_run_defers(all)")
open(p, 'w', encoding='utf-8', errors='surrogateescape').write(t)
