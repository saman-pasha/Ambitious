%% tools/gen-idl.pl -- the Web's interfaces, from names alone: the static table src/script/idl.c
%% reads, each unit's list of cases, the interfaces' numbers.
%%
%%   sh tools/gen-idl DIR            (make idl: DIR is src/script; the gate writes elsewhere and compares)
%%   cocolog -s tools/gen-idl.pl -- DIR tests/chromium.idl src/script/idl/AREA.pl ...
%%
%% An area file says which members of which interfaces Ambitious has, and nothing else of them: a
%% member's kind, whether it can be set, a method's length, the constants, the order, an interface's
%% parent, tag and unscopables are Chromium's, read from tests/chromium.idl. A name Chromium's interface
%% has not is refused; so is a member given twice.
%%
%%   area(nodes).                      the unit: script_nodes_get, script_nodes_set, script_nodes_call ...
%%   interface('Node', [ITEM ...]).    members of the interface; it may be given in several areas
%%   mixin('ParentNode', [ITEM ...]).  members several interfaces share: name it among an interface's items
%%   own('Window', [ITEM ...]).        what each instance has of its own (the window's, location's, isTrusted)
%%   tags('HTMLQuoteElement', [q, blockquote]).   HTML elements of the interface; svg/2 the same for SVG's
%%   replaceable('Window', [self ...]).           an assignment makes a plain property of it
%%   named('Option', 'HTMLOptionElement').        a constructor of another name, the case Option_new
%%   natives([name ...]).              functions a script meets that are no interface's members
%%   properties('NodeList', WHEN).     its objects have properties by index or by name of their own, which the unit answers
%%                                     (script_nodes_own, _names, _put, _delete): WHEN is first, before the object's
%%                                     others (a form's controls), or last, after them and the prototypes'
%%   properties('FileList', WHEN, AREA).          the same, answered by another area's unit
%%   hidden([name ...]).               values the unit keeps on its objects, which no script sees: KEPT_name (idl_set_field)
%%
%% ITEM is one of
%%   NAME                      answered by the unit's C, the case Interface_NAME (a mixin's: Mixin_NAME)
%%   NAME = case(CASE)         answered by another member's case, of this area or another
%%   NAME = same               its C is asked once an object, and its answer kept
%%   NAME = promise            a method that returns a promise: a wrong receiver or too few arguments reject it
%%   NAME = forwards(ATTRIBUTE), forwards(ATTRIBUTE, HOW)
%%                             an object; a value written to NAME is written to its ATTRIBUTE (el.style = 'color: red': its cssText).
%%                             HOW (same, case(CASE)) says the rest of how it is read
%%   NAME = field(TYPE), field(TYPE, DEFAULT)
%%                             a value the object holds (idl_set_field), DEFAULT until it is given; an init dictionary's
%%                             member of the name gives it (idl_init), converted to TYPE: any (null until given), boolean,
%%                             string, nullable (a string or null), double, float, unrestricted (a double that may be NaN or infinite), long, ulong,
%%                             ulonglong, short, ushort, object, promise (any value made one), an interface's name (an object of it, or null),
%%                             enum(TYPE, [VALUE ...]) (one of these texts), union([INTERFACE ...]), made(INTERFACE) (an object
%%                             of it made of a dictionary). A type whose DEFAULT is null takes null. DEFAULT required: a
%%                             dictionary must give it
%%   NAME = field(VALUE)       the same: a number (a double), a text (a string), true or false, null (any)
%%   NAME = list(TYPE), list(TYPE, required)
%%                             a FrozenArray of a TYPE: its dictionary's sequence; an empty one until it is given
%%   NAME = slot(TYPE), slot(TYPE, DEFAULT), slot(VALUE)
%%                             a field that no dictionary gives
%%   NAME = kept(TYPE), kept(TYPE, DEFAULT)
%%                             a field a dictionary gives, but read by the unit's C (idl_field(vm, o, IDL_KEPT(AREA, CASE)))
%%   given(NAME, TYPE)         a member of its dictionary alone, for the unit's C: idl_field(vm, o, Interface_given_NAME);
%%                             TYPE may be list(TYPE)
%%   NAME = reflect(TYPE), reflect(TYPE, ATTRIBUTE), reflect(TYPE, ATTRIBUTE, DEFAULT)
%%                             a content attribute read and written, no C (src/script/reflect.c); ATTRIBUTE '' is NAME
%%                             in lower case. TYPE, in HTML's words (2.6.1): string, legacy (a string whose null is ''),
%%                             nullable, boolean, url, long, limited (a long, only non-negative numbers), ulong, positive
%%                             (only positive numbers), fallback (... with fallback), clamped(MIN, MAX), double, amount (a
%%                             double, only positive), enum([KEYWORD ...]) (its DEFAULT is MISSING/INVALID, or one for
%%                             both; ~ is null)
%%   NAME = engine(WHAT)       Array.prototype's own function (values, forEach ...)
%%   static(NAME)              a function of the interface object
%%   constructor               new Interface(...), the case Interface_new; constructor = case('Event_new') another's: an
%%                             event interface that is only its fields needs no C
%%   htmlconstructor           HTML's constructor of elements, which a class of a custom element calls: the case
%%                             Interface_new, asked by every interface below it too
%%   handlers                  every on* attribute of the interface's not named otherwise
%%   iterator, iterator(NAME)  Symbol.iterator, Array.prototype.values itself or the method NAME
%%   pairs, pairs(values)      what an iterable, a maplike or a setlike has: entries, keys, values, forEach, and Symbol.iterator,
%%                             which is entries (a setlike's: values). The unit's one function answers them all:
%%                             script_AREA_pair, an object's pair by its place

:- dynamic d_iface/5, d_window/1, d_own/2, d_space/2, d_alias/2.
:- dynamic given/2, f_properties/3, area_file/2, f_interface/3, f_mixin/3, f_own/3, f_tags/3, f_replaceable/2, f_named/3, f_native/2.
:- dynamic shared_new/2, name_no/2, num/2, case_no/3, case_kind/3, member/7, handler_no/2.

main :-
    current_prolog_flag(argv, [_|Args]),
    catch(idl_main(Args), E, ( idl_error(E), halt(2) )).

idl_error(refused(Where, Why)) :- !, format(user_error, 'gen-idl: ~w: ~w~n', [Where, Why]).
idl_error(E) :- format(user_error, 'gen-idl: ~q~n', [E]).

refuse(Where, Fmt, Args) :- format(atom(Why), Fmt, Args), throw(refused(Where, Why)).

idl_main([Dir, Dump|Files]) :-
    idl_dump(Dump),
    msort(Files, Fs),
    idl_facts(Fs, 1),
    idl_listed(Names),
    idl_number(Names),
    nb_setval(names, 0), idl_name('', _),
    idl_given,
    findall(I, ( f_interface(I, _, _) ; f_own(I, _, _) ; member(I, Names) ), Is0), list_to_set(Is0, Is),
    forall(member(I, Is), idl_members(I)),
    forall(shared_new(I, C), idl_shared_new(I, C)),
    idl_mixed,
    idl_write_interfaces(Dir, Names),
    forall(area_file(A, _), idl_write_area(Dir, A)),
    idl_write_table(Dir, Names).

%% ---- Chromium's interfaces ----

idl_dump(File) :-
    ( read_file_to_codes(File, Cs) -> true ; refuse(File, 'no such file', []) ),
    string_codes(S, Cs),
    split_string(S, '\n', '', Ls),
    forall(member(L, Ls), idl_dump_line(L)).

idl_dump_line(L) :- string_length(L, 0), !.
idl_dump_line(L) :-
    split_string(L, '|', ' ', Fs),
    maplist([X, Y]>>atom_string(Y, X), Fs, As),
    idl_dump_fields(As), !.
idl_dump_line(L) :- refuse('chromium.idl', 'a line it does not know: ~w', [L]).

idl_dump_fields([A]) :- atomic_list_concat([Alias, Real], ' = ', A), assertz(d_alias(Alias, Real)).
idl_dump_fields([window, _, _, Ms]) :- assertz(d_window(Ms)).
idl_dump_fields([A, _, Ss, Ms]) :- atom_concat('own ', N, A), !, ( Ms == '' -> M = Ss ; M = Ms ), assertz(d_own(N, M)).
idl_dump_fields([A, _, Ss, _]) :- atom_concat('namespace ', N, A), !, assertz(d_space(N, Ss)).
idl_dump_fields([A, C, Ss, Ms]) :-
    ( atomic_list_concat([N, P], ' : ', A) -> true ; N = A, P = '' ),
    ( C == none -> K = none ; atom_concat('new(', C1, C), atom_concat(C2, ')', C1), atom_number(C2, K) ),
    assertz(d_iface(N, P, K, Ss, Ms)).

%% the members a list of the dump gives, in its order: m(Name, Kind, Number, Flags), the kinds
%% get, set, method (its length), const (its value) and sym (its text)
idl_dump_members(Text, Ms) :-
    atomic_list_concat(Ts, ' ', Text),
    findall(M, ( member(T, Ts), T \== '', idl_token(T, M) ), Ms).

idl_token(T0, m(Name, Kind, N, Flags)) :-
    (   sub_atom(T0, B, 1, _, '{'), atom_concat(_, '}', T0)
    ->  sub_atom(T0, 0, B, _, T), B1 is B + 1, sub_atom(T0, B1, _, 1, Flags)
    ;   T = T0, Flags = usual
    ),
    idl_token_kind(T, Name, Kind, N), !.
idl_token(T, _) :- refuse('chromium.idl', 'a member it does not know: ~w', [T]).

idl_token_kind(T, Name, sym, V) :- sub_atom(T, 0, 2, _, '@@'), ( sub_atom(T, B, 1, _, ':') -> sub_atom(T, 0, B, _, Name), B1 is B + 1, sub_atom(T, B1, _, 0, V) ; sub_atom(T, B, 2, _, '()'), sub_atom(T, 0, B, _, Name), V = '' ).
idl_token_kind(T, Name, method, N) :- sub_atom(T, B, 2, _, '()'), sub_atom(T, 0, B, _, Name), B2 is B + 2, sub_atom(T, B2, _, 0, A), atom_number(A, N).
idl_token_kind(T, Name, const, N) :- sub_atom(T, B, 1, _, ':'), sub_atom(T, 0, B, _, Name), B1 is B + 1, sub_atom(T, B1, _, 0, A), ( atom_number(A, N) -> true ; N = A ).
idl_token_kind(T, Name, set, 0) :- atom_concat(Name, '=', T).
idl_token_kind(T, T, get, 0).

%% ---- the areas' files ----

idl_facts([], _).
idl_facts([F|Fs], N) :-
    open(F, read, S),
    read_term(S, T0, []),
    ( T0 = area(A) -> true ; refuse(F, 'its first fact is not area(NAME)', []) ),
    file_base_name(F, B), ( atom_concat(A, '.pl', B) -> true ; refuse(F, 'its area is ~w', [A]) ),
    assertz(area_file(A, N)),
    idl_read(S, F, A),
    close(S),
    N1 is N + 1,
    idl_facts(Fs, N1).

idl_read(S, F, A) :-
    read_term(S, T, []),
    ( T == end_of_file -> true ; ( idl_fact(T, A) -> true ; refuse(F, 'a fact it does not know: ~q', [T]) ), idl_read(S, F, A) ).

idl_fact(interface(I, Ms), A) :- ( d_iface(I, _, _, _, _) ; d_space(I, _) ), !, assertz(f_interface(I, A, Ms)).
idl_fact(interface(I, _), A) :- refuse(A, 'Chromium has no interface ~w', [I]).
idl_fact(mixin(M, Ms), A) :- ( f_mixin(M, _, _) -> refuse(A, 'the mixin ~w is given twice', [M]) ; assertz(f_mixin(M, A, Ms)) ).
idl_fact(own(I, Ms), A) :- assertz(f_own(I, A, Ms)).
idl_fact(tags(I, Ts), _) :- forall(member(T, Ts), assertz(f_tags(html, T, I))).
idl_fact(svg(I, Ts), _) :- forall(member(T, Ts), assertz(f_tags(svg, T, I))).
idl_fact(replaceable(I, Ns), _) :- forall(member(N, Ns), assertz(f_replaceable(I, N))).
idl_fact(named(N, I), A) :- d_iface(N, _, _, _, _), atom_concat(N, '_new', C), idl_case(A, C, new, K), assertz(f_named(N, I, A-K)).
idl_fact(hidden(Ns), A) :- forall(member(N, Ns), ( atom_concat('KEPT_', N, C), ( case_no(_, C, _) -> refuse(A, 'the hidden value ~w is given twice', [N]) ; idl_case(A, C, field, _) ) )).
idl_fact(properties(I, W), A) :- idl_fact(properties(I, W, A), A).
idl_fact(properties(I, W, B), A) :- ( W == first ; W == last ), !, ( f_properties(I, _, _) -> refuse(A, 'the properties of ~w are given twice', [I]) ; assertz(f_properties(I, B, W)) ).
idl_fact(natives(Ns), A) :- forall(member(N, Ns), ( f_native(N, B) -> refuse(A, 'the native ~w is ~w\'s', [N, B]) ; assertz(f_native(N, A)) )).

%% the interfaces there: those the areas name, the elements', and every one above them
idl_listed(Names) :-
    findall(I, ( f_interface(I, _, _) ; f_own(I, _, _) ; f_tags(_, _, I) ; f_named(_, I, _) ), Is0),
    sort(Is0, Is),
    foldl(idl_above, Is, [], Js),
    sort(Js, Names).

idl_above(I, Js, Js) :- memberchk(I, Js), !.
idl_above(I, Js, [I|Js]) :- d_space(I, _), !.
idl_above(I, Js0, Js) :-
    ( d_iface(I, P, _, _, _) -> true ; refuse(I, 'Chromium has no such interface', []) ),
    ( idl_parent(P) -> idl_above(P, Js0, Js1) ; Js1 = Js0 ),
    Js = [I|Js1].

%% a parent that is an interface (Error is the language's)
idl_parent(P) :- P \== '', P \== 'Error'.

%% numbered so that an interface's descendants follow it: a depth-first walk, siblings in the
%% characters' order
idl_number(Names) :-
    nb_setval(next, 1),
    findall(I, ( member(I, Names), \+ ( d_iface(I, P, _, _, _), idl_parent(P) ) ), Roots),
    idl_number_all(Roots, Names).

idl_number_all([], _).
idl_number_all([I|Is], Names) :-
    idl_next(I, _),
    findall(J, ( member(J, Names), d_iface(J, I, _, _, _) ), Js),
    idl_number_all(Js, Names),
    nb_getval(next, L0), L is L0 - 1,
    assertz(num(last(I), L)),
    idl_number_all(Is, Names).

idl_next(I, N) :- nb_getval(next, N), assertz(num(I, N)), N1 is N + 1, nb_setval(next, N1).

%% ---- an interface's members ----

%% where Chromium's own members of an instance are written
idl_own_text('Window', T) :- !, d_window(T).
idl_own_text('Location', T) :- !, d_own(location, T).
idl_own_text('Document', T) :- !, d_own(document, T).
idl_own_text('Navigator', T) :- !, d_own(navigator, T).
idl_own_text(I, T) :- ( d_own(I, T) -> true ; refuse(I, 'Chromium\'s dump gives no own members of it', []) ).

%% member(Of, Place, Name, Kind, Number, Flags, How): the rows of an interface, of its instances' own (own(I)) and
%% of its interface object (static(I)), unordered until written
idl_members(I) :-
    f_own(I, A, Items),
    idl_own_text(I, Text), idl_dump_members(Text, Ds),
    ( I == 'Window' -> Pre = window ; Pre = I ),
    idl_items(Items, own(I), Pre, A, Ds, []),
    fail.
idl_members(I) :-
    d_space(I, Text), !,
    idl_dump_members(Text, Ds),
    forall(f_interface(I, A, Items), idl_items(Items, I, I, A, Ds, [])),
    idl_consts(I, Ds).
idl_members(I) :-
    d_iface(I, _, _, SText, MText),
    idl_dump_members(MText, Ds), idl_dump_members(SText, Ss),
    forall(f_interface(I, A, Items), idl_items(Items, I, I, A, Ds, Ss)),
    idl_consts(I, Ds),
    forall(( nth1(K, Ss, m(N, const, V, Fl)), integer(V) ), assertz(member(static(I), K, N, const, V, Fl, value))).

%% a constructor another interface's case answers
idl_shared_new(I, C) :-
    ( case_no(A, C, K), case_kind(A, C, new) -> true ; refuse(I, 'no interface gives the case ~w', [C]) ),
    ( num(ctor(I), _) -> refuse(I, 'its constructor is given twice', []) ; true ),
    area_file(A, AN), assertz(num(ctor(I), AN-K)).

%% the constants, all of them
idl_consts(I, Ds) :- forall(( nth1(K, Ds, m(N, const, V, Fl)), integer(V) ), assertz(member(I, K, N, const, V, Fl, value))).

%% Of is the interface the rows are for, Pre the name its cases begin with
idl_items([], _, _, _, _, _).
idl_items([T|Ts], Of, Pre, A, Ds, Ss) :- idl_item(T, Of, Pre, A, Ds, Ss), !, idl_items(Ts, Of, Pre, A, Ds, Ss).
idl_items([T|_], Of, _, _, _, _) :- refuse(Of, 'a member it does not know: ~q', [T]).

idl_item(constructor, Of, Pre, A, _, _) :- !,
    ( d_iface(Of, _, none, _, _) -> refuse(Of, 'Chromium has no constructor of it', []) ; true ),
    atom_concat(Pre, '_new', C), idl_case(A, C, new, K),
    ( num(ctor(Of), _) -> refuse(Of, 'its constructor is given twice', []) ; true ),
    area_file(A, AN), assertz(num(ctor(Of), AN-K)).
idl_item(constructor = case(C), Of, _, _, _, _) :- !,
    ( d_iface(Of, _, none, _, _) -> refuse(Of, 'Chromium has no constructor of it', []) ; true ),
    assertz(shared_new(Of, C)).
idl_item(htmlconstructor, Of, Pre, A, _, _) :- !,
    atom_concat(Pre, '_new', C), idl_case(A, C, new, K), area_file(A, AN),
    num(Of, First), num(last(Of), Last),
    forall(( num(I, N), atom(I), N >= First, N =< Last, \+ memberchk(I, ['HTMLUnknownElement', 'HTMLMediaElement']) ), ( assertz(num(ctor(I), AN-K)), assertz(num(html(I), 8)) )).
idl_item(handlers, Of, _, A, Ds, _) :- !,
    forall(( nth1(K, Ds, m(N, set, _, Fl)), sub_atom(N, 0, 2, _, on), \+ idl_named(Of, A, N) ),
           ( idl_handler_type(N, Type), idl_add(Of, K, N, set, 0, Fl, handler(Type)) )).
idl_item(given(N, T0), Of, Pre, A, _, _) :- !,
    ( T0 = list(T1) -> T = seq(T1), idl_typed(T1, _, _) ; idl_typed(T0, T, _) ),
    atomic_list_concat([Pre, '_given_', N], C), idl_case(A, C, field, K), area_file(A, AN),
    idl_add(dict(Of), AN-K, N, get, 0, usual, given(AN, K, T, undefined)).
idl_item(iterator, Of, _, _, Ds, _) :- !, idl_has_iterator(Of, Ds), assertz(num(iter(Of), values)).
idl_item(iterator(N), Of, _, _, Ds, _) :- !, idl_has_iterator(Of, Ds), assertz(num(iter(Of), row(N))).
idl_item(pairs, Of, Pre, A, Ds, Ss) :- !, idl_item(pairs(entries), Of, Pre, A, Ds, Ss).
idl_item(pairs(W), Of, Pre, A, Ds, Ss) :- !,
    idl_items([entries = pair(0), keys = pair(1), values = pair(2), forEach = pair(3), iterator(W)], Of, Pre, A, Ds, Ss).
idl_item(static(T), Of, Pre, A, _, Ss) :- !,
    idl_how(T, N, How0),
    ( nth1(K, Ss, m(N, Kind, V, Fl)) -> true ; refuse(Of, 'Chromium has no static ~w', [N]) ),
    atomic_list_concat([Pre, '_static_', N], C),
    idl_answer(How0, Kind, A, C, How),
    idl_add(static(Of), K, N, Kind, V, Fl, How).
idl_item(M, Of, _, _, Ds, Ss) :- atom(M), f_mixin(M, B, Items), !, idl_items(Items, Of, M, B, Ds, Ss).
idl_item(T, Of, Pre, A, Ds, _) :-
    idl_how(T, N, How0),
    ( nth1(K, Ds, m(N, Kind, V, Fl)) -> true ; refuse(Of, 'Chromium has no member ~w', [N]) ),
    atomic_list_concat([Pre, '_', N], C),
    idl_answer(How0, Kind, A, C, How),
    idl_add(Of, K, N, Kind, V, Fl, How).

idl_how(N = How, N, How) :- !, atom(N).
idl_how(N, N, plain) :- atom(N).

idl_has_iterator(Of, Ds) :- ( memberchk(m('@@iterator', _, _, _), Ds) -> true ; refuse(Of, 'Chromium has no Symbol.iterator there', []) ).

%% an interface's on* attribute an area names itself
idl_named(Of, _, N) :- ( Of = own(I) -> f_own(I, _, Items) ; f_interface(Of, _, Items) ), member(T, Items), idl_how(T, N, _), !.

%% a handler's event: its name without on, but for four of WebKit's
idl_handler_type(onwebkitanimationend, webkitAnimationEnd) :- !.
idl_handler_type(onwebkitanimationiteration, webkitAnimationIteration) :- !.
idl_handler_type(onwebkitanimationstart, webkitAnimationStart) :- !.
idl_handler_type(onwebkittransitionend, webkitTransitionEnd) :- !.
idl_handler_type(N, T) :- atom_concat(on, T, N).

idl_add(Of, _, N, _, _, _, _) :- member(Of, _, N, _, _, _, _), !, refuse(Of, 'its member ~w is given twice', [N]).
idl_add(Of, K, N, Kind, V, Fl, How) :- assertz(member(Of, K, N, Kind, V, Fl, How)).

%% the cases the areas' own members give, each its area's, for the members that share them
idl_given :-
    forall(( ( f_interface(I, A, Items) ; f_mixin(I, A, Items) ; f_own(I0, A, Items), ( I0 == 'Window' -> I = window ; I = I0 ) ),
             member(T, Items), idl_how(T, N, How), \+ How = case(_), \+ How = forwards(_, case(_)), \+ ( How == plain, f_mixin(N, _, _) ) ),
           ( atomic_list_concat([I, '_', N], C), ( given(C, _) -> true ; assertz(given(C, A)) ) )).

%% who answers: case(Area, Number) of a unit, or the runtime
idl_answer(plain, Kind, A, C, case(AN, K, none)) :- idl_kind(Kind, Q), idl_case(A, C, Q, K), area_file(A, AN).
idl_answer(same, Kind, A, C, case(AN, K, same)) :- idl_kind(Kind, Q), idl_case(A, C, Q, K), area_file(A, AN).
idl_answer(promise, Kind, A, C, case(AN, K, promise)) :- idl_kind(Kind, Q), idl_case(A, C, Q, K), area_file(A, AN).
idl_answer(case(C), Kind, A, _, How) :-
    ( given(C, B) -> true ; refuse(A, 'no member gives the case ~w', [C]) ),
    area_file(B, AN),
    (   idl_given_field(C, B, T, D) -> idl_case(B, C, field, K), How = field(AN, K, T, D)
    ;   idl_kind(Kind, Q), idl_case(B, C, Q, K), How = case(AN, K, none)
    ).
idl_answer(field, Kind, A, C, How) :- idl_answer(field(any, undefined), Kind, A, C, How).
idl_answer(field(X), _, A, C, field(AN, K, T, D)) :- idl_typed(X, T, D), idl_case(A, C, field, K), area_file(A, AN).
idl_answer(field(T, D), _, A, C, field(AN, K, T, D)) :- idl_typed(T, _, _), idl_case(A, C, field, K), area_file(A, AN).
idl_answer(list(T), Kind, A, C, How) :- idl_answer(list(T, list), Kind, A, C, How).
idl_answer(list(T, D), _, A, C, field(AN, K, seq(T), D)) :- idl_typed(T, _, _), idl_case(A, C, field, K), area_file(A, AN).
idl_answer(slot(X), _, A, C, slot(AN, K, T, D)) :- idl_typed(X, T, D), idl_case(A, C, field, K), area_file(A, AN).
idl_answer(slot(T, D), _, A, C, slot(AN, K, T, D)) :- idl_typed(T, _, _), idl_case(A, C, field, K), area_file(A, AN).
idl_answer(kept(X), Kind, A, C, kept(AN, K, T, D)) :- idl_typed(X, T, D), idl_kind(Kind, Q), idl_case(A, C, Q, K), area_file(A, AN).
idl_answer(kept(T, D), Kind, A, C, kept(AN, K, T, D)) :- idl_typed(T, _, _), idl_kind(Kind, Q), idl_case(A, C, Q, K), area_file(A, AN).
idl_answer(forwards(To), Kind, A, C, How) :- idl_answer(forwards(To, plain), Kind, A, C, How).
idl_answer(forwards(To, H), Kind, A, C, forwards(To, How)) :- idl_answer(H, Kind, A, C, How).
idl_answer(engine(W), _, _, _, engine(W)).
idl_answer(pair(W), _, A, _, pair(AN, W)) :- area_file(A, AN).
idl_answer(reflect(T), Kind, A, C, How) :- idl_answer(reflect(T, ''), Kind, A, C, How).
idl_answer(reflect(T, At), Kind, A, C, How) :- idl_answer(reflect(T, At, none), Kind, A, C, How).
idl_answer(reflect(T, At, D), _, _, _, reflect(T, At, D)).

%% a field's type and its value until it is given: a type's own, or a value whose type is its kind
idl_typed(any, any, null) :- !.
idl_typed(boolean, boolean, false) :- !.
idl_typed(string, string, '') :- !.
idl_typed(nullable, nullable, null) :- !.
idl_typed(T, T, 0) :- memberchk(T, [double, float, unrestricted, long, ulong, ulonglong, short, ushort]), !.
idl_typed(T, T, null) :- memberchk(T, [object, promise, 'ArrayBuffer', 'Uint8Array']), !.
idl_typed(T, T, null) :- atom(T), d_iface(T, _, _, _, _), !.
idl_typed(enum(N, [V|Vs]), enum(N, [V|Vs]), V) :- !.
idl_typed(union(Is), union(Is), null) :- !, once(( member(I, Is), d_iface(I, _, _, _, _) )).
idl_typed(made(I), made(I), null) :- d_iface(I, _, _, _, _), !.
idl_typed(N, double, N) :- integer(N), !.
idl_typed(D, any, D) :- memberchk(D, [undefined, null]), !.
idl_typed(D, boolean, D) :- memberchk(D, [true, false]), !.
idl_typed(D, string, D) :- atom(D).
%% a type's number (src/script/idl_init.c); an interface no area has yet is its name's
idl_type_no(T, N) :- nth1(N, [any, boolean, string, nullable, double, long, ulong, short, ushort, float, ulonglong, object, promise, unrestricted], T), !.
idl_type_no(seq(T), N) :- !, idl_type_no(T, K), N is K + 0x10000.
idl_type_no(made(I), N) :- !, ( num(I, K) -> N is K + 0x20000 ; refuse(I, 'an interface no area has', []) ).
idl_type_no(union(Is), N) :- !, atomic_list_concat(Is, ' or ', T), idl_name(T, K), N is K + 0x40000.
idl_type_no(enum(E, Vs), N) :- !, atomic_list_concat([E|Vs], ';', T), idl_name(T, K), N is K + 0x8000.
idl_type_no(T, N) :- num(T, K), !, N is K + 16.
idl_type_no(T, N) :- idl_name(T, K), N is K + 0x4000.

%% a shared case that is a field: its type and default
idl_given_field(C, A, T, D) :-
    ( f_interface(I, A, Items) ; f_mixin(I, A, Items) ; f_own(I0, A, Items), ( I0 == 'Window' -> I = window ; I = I0 ) ),
    atom_concat(I, R, C), atom_concat('_', N, R), memberchk(N = F, Items),
    ( F = field(X) -> idl_typed(X, T, D) ; F = field(T, D) -> true ; F == field, T = any, D = undefined ), !.

idl_kind(get, get). idl_kind(set, get). idl_kind(set, set) :- fail. idl_kind(method, call). idl_kind(const, get).

%% a unit's case: numbered from 1 in the order the area first names it, the kinds asked of it noted
%% (get, set, call, new, field), so that a unit defines the functions its cases need and no other
idl_case(A, C, Q, K) :-
    (   case_no(A, C, K) -> true
    ;   aggregate_all(count, case_no(A, _, _), K0), K is K0 + 1, assertz(case_no(A, C, K))
    ),
    ( case_kind(A, C, Q) -> true ; assertz(case_kind(A, C, Q)) ).

%% a field is no case of the unit's
idl_mixed :- case_kind(A, C, field), case_kind(A, C, Q), Q \== field, !, refuse(A, '~w is a field and a case', [C]).
idl_mixed.

%% ---- the files written ----

%% a name's number (IDL_NAME_AT, IDL_NAMES)
idl_name(N, K) :- name_no(N, K), !.
idl_name(N, K) :- nb_getval(names, K), assertz(name_no(N, K)), K1 is K + 1, nb_setval(names, K1).
%% a handler's event type's number, from 1
idl_handler(T, K) :- handler_no(T, K), !.
idl_handler(T, K) :- aggregate_all(count, handler_no(_, _), K0), K is K0 + 1, assertz(handler_no(T, K)).

idl_head(S, What) :-
    format(S, '/* ~w\n   Generated by tools/gen-idl.pl from the facts of src/script/idl and tests/chromium.idl\n   (make idl); do not edit. */\n', [What]).

idl_write_interfaces(Dir, Names) :-
    atomic_list_concat([Dir, '/idl/interfaces.h'], F), open(F, write, S),
    idl_head(S, 'src/script/idl/interfaces.h -- the interfaces\' numbers: an interface\'s descendants follow it.'),
    format(S, '#ifndef AMB_IDL_INTERFACES_H\n#define AMB_IDL_INTERFACES_H\nenum {\n', []),
    findall(N-I, ( member(I, Names), num(I, N) ), Ps0), msort(Ps0, Ps),
    forall(member(N-I, Ps), format(S, '    IDL_~w = ~w,\n', [I, N])),
    nb_getval(next, Next),
    format(S, '    IDL_N = ~w\n};\n#endif\n', [Next]),
    close(S).

idl_write_area(Dir, A) :-
    area_file(A, AN),
    atomic_list_concat([Dir, '/idl/', A, '.h'], F), open(F, write, S),
    format(atom(W), 'src/script/idl/~w.h -- the cases the unit of src/script/idl/~w.pl answers.', [A, A]),
    idl_head(S, W),
    upcase_atom(A, U),
    format(S, '#ifndef AMB_IDL_~w_H\n#define AMB_IDL_~w_H\n', [U, U]),
    findall(K-C, case_no(A, C, K), Cs0), msort(Cs0, Cs),
    ( Cs == [] -> true
    ; format(S, 'enum {\n', []),
      forall(member(K-C, Cs), ( case_kind(A, C, field) -> V is AN * 65536 + K, format(S, '    ~w = ~w,   /* a field */\n', [C, V]) ; format(S, '    ~w = ~w,\n', [C, K]) )),
      format(S, '    AREA_~w = ~w\n};\n', [A, AN]) ),
    findall(N, f_native(N, A), Ns),
    ( Ns == [] -> true
    ; format(S, '/* its natives (idl_native) */\nenum {\n', []),
      forall(nth1(K, Ns, N), ( V is 0x20000000 + AN * 4096 + K, format(S, '    NATIVE_~w = ~w,\n', [N, V]) )),
      format(S, '    NATIVES_~w = ~w\n};\n', [A, AN]) ),
    forall(idl_unit_fn(A, Q, _), ( idl_unit_proto(Q, A, P), format(S, '~w;\n', [P]) )),
    format(S, '#endif\n', []),
    close(S).

%% the functions a unit defines, by what is asked of its cases
idl_unit_fn(A, Q, A) :- member(Q, [get, set, call, new]), once(idl_asked(A, Q)).
idl_unit_fn(A, native, A) :- once(f_native(_, A)).
idl_unit_fn(A, Q, A) :- once(f_properties(_, A, _)), member(Q, [own, names, put, delete]).
idl_unit_fn(A, pair, A) :- area_file(A, AN), once(member(_, _, _, _, _, _, pair(AN, _))).
idl_asked(A, get) :- case_kind(A, _, get).
idl_asked(A, set) :- area_file(A, AN), ( member(_, _, _, set, _, _, case(AN, _, _)) ; member(_, _, _, set, _, _, kept(AN, _, _, _)) ).
idl_asked(A, call) :- case_kind(A, _, call).
idl_asked(A, new) :- case_kind(A, _, new).

idl_unit_proto(get, A, P) :- format(atom(P), 'jv script_~w_get(js_vm *vm, uint32_t m, uint32_t o)', [A]).
idl_unit_proto(set, A, P) :- format(atom(P), 'void script_~w_set(js_vm *vm, uint32_t m, uint32_t o, jv v)', [A]).
idl_unit_proto(call, A, P) :- format(atom(P), 'jv script_~w_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc)', [A]).
idl_unit_proto(new, A, P) :- format(atom(P), 'jv script_~w_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt)', [A]).
idl_unit_proto(own, A, P) :- format(atom(P), 'int script_~w_own(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv *v, uint32_t *flags)', [A]).
idl_unit_proto(names, A, P) :- format(atom(P), 'void script_~w_names(js_vm *vm, uint32_t o, int enumerable, uint32_t arr)', [A]).
idl_unit_proto(put, A, P) :- format(atom(P), 'int script_~w_put(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv v, int *handled)', [A]).
idl_unit_proto(delete, A, P) :- format(atom(P), 'int script_~w_delete(js_vm *vm, uint32_t o, uint32_t key, uint32_t i)', [A]).
idl_unit_proto(pair, A, P) :- format(atom(P), 'int script_~w_pair(js_vm *vm, uint32_t o, uint32_t i, jv *k, jv *v)', [A]).
idl_unit_proto(native, A, P) :- format(atom(P), 'jv script_~w_native(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc)', [A]).

idl_write_table(Dir, Names) :-
    atomic_list_concat([Dir, '/idl_table.c'], F), open(F, write, S),
    idl_head(S, 'src/script/idl_table.c -- the interfaces and their members as the runtime (src/script/idl.c) reads them.'),
    format(S, '#include <vector.pl>\n#include <amb.pl>\namb_interface(dom);\namb_interface(net);\namb_interface(script);\n#include "script.h"\n#include "../js/js.h"\n#include "idl.h"\n', []),
    findall(N-I, ( member(I, Names), num(I, N) ), Ps0), msort(Ps0, Ps),
    idl_rows(S, Ps),
    nb_getval(next, Next),
    format(S, '/* an interface: its name, the one above, the last below, its members\' rows (its prototype\'s, its instances\'\n   own, its interface object\'s: the first, how many), its constructor\'s length, unit and case, its tag, its\n   unscopables, its iterator, its flags, the unit of its objects\' properties, its dictionary\'s rows */\n', []),
    format(S, 'const idl_iface IDL_IFACES[~w] = {\n    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },\n', [Next]),
    forall(member(N-I, Ps), idl_write_iface(S, N, I)),
    format(S, '};\n', []),
    idl_write_tags(S),
    idl_write_names(S),
    idl_write_dispatch(S),
    close(S).

%% the rows, an interface's together in Chromium's order; their places by name after them
idl_rows(S, Ps) :-
    format(S, '/* a member: its name, its interface, its flags, its length, who answers it */\nconst idl_row IDL_ROWS[] = {\n    { 0, 0, 0, 0, 0, 0, 0, 0, 0 },\n', []),
    nb_setval(row, 1),
    forall(member(N-I, Ps), ( idl_rows_of(S, I, N), idl_rows_of(S, own(I), N), idl_rows_of(S, static(I), N), idl_rows_of(S, dict(I), N) )),
    nb_getval(row, R),
    format(S, '};\nconst uint32_t IDL_NROWS = ~w;\n', [R]),
    idl_write_inits(S, Ps).

%% the fields an init dictionary gives, each interface's by their names (a mixin's before them, as its dictionary is above
%% the interface's): the order Web IDL reads a dictionary's members in
idl_write_inits(S, Ps) :-
    format(S, '/* the rows an init dictionary gives, each interface\'s in the order Web IDL reads them */\nconst uint16_t IDL_INITS[] = {', []),
    nb_setval(init, 0),
    forall(member(_-I, Ps),
           ( findall(X-N-R, idl_init_member(I, N, X, R), Ms0), sort(Ms0, Ms),
             nb_getval(init, F), length(Ms, C), E is F + C, nb_setval(init, E),
             assertz(num(inits(I), F-C)),
             ( Ms == [] -> true ; format(S, '\n   ', []) ),
             forall(member(_-_-R, Ms), format(S, ' ~w,', [R])) )),
    format(S, ' 0\n};\n', []).
idl_init_member(I, N, X, R) :-
    ( Of = I ; Of = dict(I) ), member(Of, _, N, _, _, _, How),
    ( How = field(AN, K, _, _) ; How = kept(AN, K, _, _) ; How = given(AN, K, _, _) ),
    num(row(Of, N), R), area_file(A, AN), case_no(A, C, K),
    ( atom_concat(I, '_', P), atom_concat(P, _, C) -> X = 1 ; X = 0 ).

idl_rows_of(S, Of, IN) :-
    nb_getval(row, First),
    ( Of == own('Window') -> idl_window_rows(S, IN) ; true ),
    findall(r(K, N, Kind, V, Fl, How), member(Of, K, N, Kind, V, Fl, How), Rs0), sort(1, @<, Rs0, Rs),
    forall(member(r(_, N, Kind, V, Fl, How), Rs), idl_write_row(S, Of, IN, N, Kind, V, Fl, How)),
    nb_getval(row, End), Count is End - First,
    assertz(num(rows(Of), First-Count)).

%% the interface objects among the window's own: the named constructors and the old names first, then the
%% interfaces and the namespaces against the characters' order (V8's order)
idl_window_rows(S, IN) :-
    forall(( member(N, ['Option', 'Image', 'Audio']), f_named(N, I, A-M) ),
           ( d_iface(N, _, Len, _, _), num(I, K), area_file(A, AN), idl_window_row(S, IN, N, Len, 7, AN, M, K) )),
    findall(N-I, ( member(N, [webkitURL, webkitRTCPeerConnection, webkitMediaStream, 'WebKitMutationObserver', 'WebKitCSSMatrix', 'FeaturePolicy']),
                   d_alias(N, I), num(I, _) ), As),
    findall(I-I, ( num(I, _), atom(I) ), Is0), sort(0, @>=, Is0, Is),
    append(As, Is, All),
    forall(member(N-I, All), ( num(I, K), idl_window_row(S, IN, N, 0, 6, 0, 0, K) )).
idl_window_row(S, IN, N, Len, H, A, M, Arg) :-
    idl_name(N, At), nb_getval(row, R), R1 is R + 1, nb_setval(row, R1),
    format(S, '    { ~w, ~w, 1030, ~w, ~w, ~w, ~w, ~w, 0 }, /* window ~w */\n', [At, IN, Len, H, A, M, Arg, N]).

%% flags (idl.h): 1 enumerable, 2 configurable, 4 writable; 8 attribute, 16 settable, 32 method, 64 constant,
%% 128 replaceable, 256 promise, 512 same, 1024 an instance's own, 2048 the interface object's, 4096 a wrong receiver
%% asks nothing, 8192 what is written goes to an attribute of the object it gives
idl_write_row(S, Of, IN, N, Kind, V, Fl, How0) :-
    ( How0 = reflect(T, '', D) -> downcase_atom(N, L), How = reflect(T, L, D) ; How = How0 ),   % the member's own name's
    idl_flags(Kind, Fl, F0),
    ( Of = own(W) -> ( f_replaceable(W, N) -> F1 is F0 \/ 1152 ; F1 is F0 \/ 1024 ) ; Of = static(_) -> F1 is F0 \/ 2048 ; Of = dict(_) -> F1 = 0 ; F1 = F0 ),
    idl_row_how(How, Kind, V, F1, F2, H, A, M, Arg1, Arg2),
    ( idl_lenient(Of, N) -> F is F2 \/ 4096 ; F = F2 ),
    ( Kind == method -> Len = V ; Len = 0 ),
    idl_name(N, At),
    nb_getval(row, R), R1 is R + 1, nb_setval(row, R1),
    assertz(num(row(Of, N), R)),
    format(S, '    { ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w }, /* ~w ~w */\n', [At, IN, F, Len, H, A, M, Arg1, Arg2, Of, N]).

idl_flags(Kind, usual, F) :- !, ( Kind == method -> F = 39 ; Kind == const -> F = 65 ; Kind == set -> F = 27 ; F = 11 ).
idl_flags(Kind, Fl, F) :-
    ( sub_atom(Fl, _, 1, _, e) -> E = 1 ; E = 0 ), ( sub_atom(Fl, _, 1, _, c) -> C = 2 ; C = 0 ), ( sub_atom(Fl, _, 1, _, w) -> W = 4 ; W = 0 ),
    ( Kind == method -> K = 32 ; Kind == const -> K = 64 ; Kind == set -> K = 24 ; K = 8 ),
    F is E + C + W + K.

%% [LegacyLenientThis]: read on another object undefined, written nothing
idl_lenient(_, onmouseenter).
idl_lenient(_, onmouseleave).
idl_lenient('Document', onreadystatechange).

%% how a row is answered: 0 a case, 1 a field, 2 reflection, 3 the engine's, 4 a handler, 5 a constant,
%% 6 an interface, 7 a constructor of another name, 8 pairs walked
idl_row_how(value, _, V, F, F, 5, 0, 0, V, 0).
idl_row_how(case(A, M, W), _, _, F0, F, 0, A, M, 0, 0) :- ( W == promise -> F is F0 \/ 256 ; W == same -> F is F0 \/ 512 ; F = F0 ).
idl_row_how(field(A, M, T, D), _, _, F, F, 1, A, M, Arg1, Arg2) :- idl_default(D, K, Arg2), idl_type_no(T, N), Arg1 is K + N * 256.
idl_row_how(slot(A, M, T, D), Kind, V, F0, F, H, A, M, Arg1, Arg2) :- idl_row_how(field(A, M, T, D), Kind, V, F0, F, H, A, M, Arg1, Arg2).
idl_row_how(given(A, M, T, D), Kind, V, F0, F, H, A, M, Arg1, Arg2) :- idl_row_how(field(A, M, T, D), Kind, V, F0, F, H, A, M, Arg1, Arg2).
idl_row_how(kept(A, M, T, D), _, _, F, F, 0, A, M, Arg1, Arg2) :- idl_default(D, K, Arg2), idl_type_no(T, N), Arg1 is K + N * 256.
idl_row_how(forwards(To, How), K, V, F0, F, H, A, M, At, 0) :- idl_row_how(How, K, V, F0, F1, H, A, M, _, _), F is F1 \/ 8192, idl_name(To, At).
idl_row_how(engine(W), _, _, F, F, 3, 0, 0, At, 0) :- idl_name(W, At).
idl_row_how(pair(A, W), _, _, F, F, 8, A, W, 0, 0).
idl_row_how(handler(T), _, _, F, F, 4, 0, M, At, 0) :- idl_name(T, At), idl_handler(T, M).
idl_row_how(reflect(T, A0, D), _, _, F, F, 2, 0, M, At, DA) :- idl_reflected(T, M, X), idl_name(A0, At), idl_reflect_default(X, D, DA).

%% a field's value until it is given: its kind and its number or its text's place
idl_default(undefined, 0, 0) :- !.
idl_default(null, 1, 0) :- !.
idl_default(false, 2, 0) :- !.
idl_default(true, 3, 0) :- !.
idl_default(required, 6, 0) :- !.
idl_default(list, 7, 0) :- !.
idl_default(N, 4, N) :- integer(N), !.
idl_default(A, 5, At) :- idl_name(A, At).

%% the reflected types (reflect.c): their numbers, and what their default is
idl_reflected(string, 1, text). idl_reflected(boolean, 2, none). idl_reflected(long, 3, number). idl_reflected(ulong, 4, number).
idl_reflected(url, 5, none). idl_reflected(nullable, 6, none). idl_reflected(double, 7, number).
idl_reflected(positive, 8, number). idl_reflected(enum(Ks), 9, enum(Ks)). idl_reflected(limited, 10, number).
idl_reflected(fallback, 11, number). idl_reflected(clamped(A, B), 12, range(A, B)). idl_reflected(legacy, 13, none).
idl_reflected(amount, 14, number).

idl_reflect_default(_, none, 0) :- !.
idl_reflect_default(number, D, N) :- integer(D), !, N is D /\ 0xFFFFFFFF.
idl_reflect_default(range(A, B), D, At) :- format(atom(T), '~w,~w,~w', [D, A, B]), idl_name(T, At).
idl_reflect_default(text, D, At) :- idl_name(D, At).
idl_reflect_default(enum(Ks), D, At) :- ( D = M/J -> true ; M = D, J = D ), atomic_list_concat(Ks, ',', K), format(atom(T), '~w;~w;~w', [K, M, J]), idl_name(T, At).

idl_write_iface(S, N, I) :-
    idl_name(I, At),
    ( d_iface(I, P, Ctor, _, Ms) -> Sp = 0 ; d_space(I, Ms), P = '', Ctor = none, Sp = 1 ),
    ( idl_parent(P) -> num(P, PN) ; PN = 0 ),
    ( P == 'Error' -> Fl = 2 ; Fl = Sp ),
    ( num(last(I), L) -> true ; L = N ),
    num(rows(I), F-C), num(rows(static(I)), SF-SC), idl_own_rows(I, OF-OC), num(inits(I), IF-IC),
    ( num(ctor(I), CA-CM) -> true ; CA = 0, CM = 0 ),
    ( integer(Ctor) -> Len = Ctor ; Len = 0 ),
    ( num(html(I), Html) -> true ; Html = 0 ),
    ( Ctor == none -> Fl1 is Fl + Html ; Fl1 is Fl + 4 + Html ),   % 1 a namespace, 2 below Error, 4 Chromium constructs one, 8 HTML's constructor
    idl_properties(I, Pr),
    idl_dump_members(Ms, Ds),
    ( memberchk(m('@@toStringTag', _, Tag, _), Ds) -> idl_name(Tag, TagAt) ; TagAt = 0 ),
    ( memberchk(m('@@unscopables', _, Un, _), Ds) -> idl_unscopables(I, Un, Un1), idl_name(Un1, UnAt) ; UnAt = 0 ),
    ( num(iter(I), values) -> It = 65535 ; num(iter(I), row(M)) -> num(row(I, M), It) ; It = 0 ),
    format(S, '    { ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w, ~w }, /* ~w: ~w */\n',
           [At, PN, L, F, C, OF, OC, SF, SC, Len, CA, CM, TagAt, UnAt, It, Fl1, Pr, IF, IC, N, I]).

%% the unit that answers its objects' properties by index and name (256 more: before their others), its own or the one
%% above's
idl_properties(I, P) :-
    f_properties(I, A, W), !,
    ( area_file(A, N) -> true ; refuse(I, 'no facts file is of the area ~w', [A]) ),
    ( W == first -> P is N + 256 ; P = N ).
idl_properties(I, P) :- d_iface(I, U, _, _, _), idl_parent(U), !, idl_properties(U, P).
idl_properties(_, 0).

%% the rows an interface's instances have of their own: its own, else those of the nearest above that has some
idl_own_rows(I, R) :- num(rows(own(I)), F-C), C > 0, !, R = F-C.
idl_own_rows(I, R) :- d_iface(I, P, _, _, _), idl_parent(P), !, idl_own_rows(P, R).
idl_own_rows(_, 0-0).

%% the unscopables that are there
idl_unscopables(I, T, U) :-
    atomic_list_concat(Ns, ',', T),
    findall(N, ( member(N, Ns), once(member(I, _, N, _, _, _, _)) ), Us),
    atomic_list_concat(Us, ',', U).

%% an element's interface by its name, each list in its names' order
idl_write_tags(S) :-
    forall(member(Ns-V, [html-'IDL_HTML_TAGS', svg-'IDL_SVG_TAGS']),
           ( findall(T-I, f_tags(Ns, T, I), Ts0), sort(Ts0, Ts), length(Ts, N),
             format(S, 'const idl_tag ~w[] = {\n', [V]),
             forall(member(T-I, Ts), ( idl_name(T, At), num(I, K), format(S, '    { ~w, ~w }, /* ~w ~w */\n', [At, K, T, I]) )),
             format(S, '    { 0, 0 }\n};\nconst uint32_t ~w_N = ~w;\n', [V, N]) )).

%% the names' text, each name's place in it; the first private key of each area's cases, then the handlers' (idl.c)
idl_write_names(S) :-
    findall(K-N, name_no(N, K), Ns0), msort(Ns0, Ns),
    foldl([K-N, A0, A1]>>( atom_length(N, L), A1 is A0 + L + 1, assertz(num(name_at(K), A0)) ), Ns, 0, End),
    format(S, 'const char IDL_NAMES[~w] =\n', [End]),
    forall(member(_-N, Ns), ( idl_c_text(N, T), format(S, '    "~w\\0"\n', [T]) )),
    length(Ns, Count),
    format(S, '    ;\nconst uint32_t IDL_NAME_AT[~w] = {', [Count]),
    forall(member(K-_, Ns), ( num(name_at(K), A), ( K mod 16 =:= 0 -> format(S, '\n   ', []) ; true ), format(S, ' ~w,', [A]) )),
    format(S, '\n};\nconst uint32_t IDL_NNAMES = ~w;\n', [Count]),
    findall(AN-A, area_file(A, AN), As0), msort(As0, As),
    format(S, 'const uint32_t IDL_AREA_AT[] = { 0,', []),
    foldl([_-A, B0, B1]>>( format(S, ' ~w,', [B0]), aggregate_all(count, case_no(A, _, _), C), B1 is B0 + C ), As, 0, Cases),
    aggregate_all(count, handler_no(_, _), Hs), Keys is Cases + Hs + 1,
    format(S, ' 0 };\nconst uint32_t IDL_HANDLER_AT = ~w, IDL_NKEYS = ~w;\n', [Cases, Keys]),
    findall(K-T, handler_no(T, K), Ts0), msort(Ts0, Ts),
    Hs1 is Hs + 1,
    format(S, '/* the event handler attributes\' types, each at its number */\nconst uint32_t IDL_HANDLERS[~w] = { 0,', [Hs1]),
    forall(member(_-T, Ts), ( name_no(T, N), format(S, ' ~w,', [N]) )),
    format(S, ' };\nconst uint32_t IDL_NHANDLERS = ~w;\n', [Hs]).

idl_c_text(N, T) :- atom_codes(N, Cs), idl_c_codes(Cs, Ds), atom_codes(T, Ds).
idl_c_codes([], []).
idl_c_codes([0'"|Cs], [0'\\, 0'"|Ds]) :- !, idl_c_codes(Cs, Ds).
idl_c_codes([0'\\|Cs], [0'\\, 0'\\|Ds]) :- !, idl_c_codes(Cs, Ds).
idl_c_codes([C|Cs], [C|Ds]) :- idl_c_codes(Cs, Ds).

%% the units called by their areas' numbers
idl_write_dispatch(S) :-
    findall(N-A, area_file(A, N), As0), msort(As0, As),
    forall(member(_-A, As), format(S, '#include "idl/~w.h"\n', [A])),
    idl_dispatch(S, As, get, 'jv idl_area_get(js_vm *vm, uint32_t area, uint32_t m, uint32_t o)', 'm, o', 'return ', 'return JV_UNDEF;'),
    idl_dispatch(S, As, set, 'void idl_area_set(js_vm *vm, uint32_t area, uint32_t m, uint32_t o, jv v)', 'm, o, v', '', ''),
    idl_dispatch(S, As, call, 'jv idl_area_call(js_vm *vm, uint32_t area, uint32_t m, uint32_t o, uint32_t args, uint32_t argc)', 'm, o, args, argc', 'return ', 'return JV_UNDEF;'),
    idl_dispatch(S, As, new, 'jv idl_area_new(js_vm *vm, uint32_t area, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt)', 'm, iface, args, argc, newt', 'return ', 'return JV_UNDEF;'),
    idl_dispatch(S, As, own, 'int idl_area_own(js_vm *vm, uint32_t area, uint32_t o, uint32_t key, uint32_t i, jv *v, uint32_t *flags)', 'o, key, i, v, flags', 'return ', 'return 0;'),
    idl_dispatch(S, As, names, 'void idl_area_names(js_vm *vm, uint32_t area, uint32_t o, int enumerable, uint32_t arr)', 'o, enumerable, arr', '', ''),
    idl_dispatch(S, As, put, 'int idl_area_put(js_vm *vm, uint32_t area, uint32_t o, uint32_t key, uint32_t i, jv v, int *handled)', 'o, key, i, v, handled', 'return ', 'return 1;'),
    idl_dispatch(S, As, delete, 'int idl_area_delete(js_vm *vm, uint32_t area, uint32_t o, uint32_t key, uint32_t i)', 'o, key, i', 'return ', 'return -1;'),
    idl_dispatch(S, As, pair, 'int idl_area_pair(js_vm *vm, uint32_t area, uint32_t o, uint32_t i, jv *k, jv *v)', 'o, i, k, v', 'return ', 'return 0;'),
    idl_dispatch(S, As, native, 'jv idl_area_native(js_vm *vm, uint32_t area, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc)', 'id, callee, thisv, args, argc', 'return ', 'return JV_UNDEF;').

idl_dispatch(S, As, Q, Proto, Args, Ret, End) :-
    findall(N-A, ( member(N-A, As), once(idl_unit_fn(A, Q, _)) ), Us),
    format(S, '~w {\n', [Proto]),
    ( Us == [] -> true
    ; format(S, '    switch (area) {\n', []),
      forall(member(N-A, Us), ( Ret == '' -> format(S, '    case ~w: script_~w_~w(vm, ~w); return;\n', [N, A, Q, Args])
                              ; format(S, '    case ~w: ~wscript_~w_~w(vm, ~w);\n', [N, Ret, A, Q, Args]) )),
      format(S, '    default: break;\n    }\n', []) ),
    format(S, '    ~w\n}\n', [End]).
