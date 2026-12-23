// Functions declared in blocks of sloppy code (ECMA-262 B.3.2, B.3.3): each also sets a var of its name in the function, the
// script or an eval's caller round it, where its declaration stands; a var named arguments; an eval's var past a catch's
// parameter and past a function's own name

// at the script's own top
console.log(typeof top1, typeof top2, typeof top3);
{ function top1() { return 1; } }
if (true) function top2() { return 2; } else function top3() { return 3; }
switch (top1()) { case 1: function top4() { return top1() + top2(); } default: function top5() { return top5.name; } }
console.log(top1(), top2(), typeof top3, top4(), top5());
for (let i = 0; i < 2; i++) { function top6() { return i; } }
try { throw top6; } catch (top6) { { function top6() { return 'inner'; } } console.log(top6()); }
console.log(top6());

// each a program of its own: compiled as one by an eval in the global scope, whose names go when it is done
const programs = [
    "{ function f(){return 1} { function f(){return 2} } } console.log(f());",
    "let f = 0; { { function f(){return 2} } } console.log(typeof f);",
    "{ let f = 1; { function f(){} } } console.log(typeof f);",
    "for (let f = 0; f < 1; f++) { function f(){} } console.log(typeof f);",
    "for (let f of [1]) { { function f(){} } } console.log(typeof f);",
    "try { throw 1; } catch (f) { { function f(){} } } console.log(typeof f);",
    "try { throw {f: 1}; } catch ({f}) { { function f(){} } } console.log(typeof f);",
    "try { throw 1; } catch (f) { if (1) function f(){} } console.log(typeof f);",
    "{ l: function f(){} } console.log(typeof f);",
    "{ f = 1; function f(){} } console.log(typeof f);",
    "{ function f(){return 1} f = 5; } console.log(typeof f);",
    "(function ({f}) { { function f(){} } console.log(typeof f); })({f: 1});",
    "(function (a = f, f) { { function f(){} } console.log(typeof f); })(1, 2);",
    "((f) => { { function f(){} } console.log(typeof f); })(1);",
    "(f => { { function f(){} } console.log(typeof f); })(1);",
    "(function f() { console.log(typeof f); { function f(){return 1} } console.log(f()); })();",
    "(function () { { function arguments(){} } console.log(typeof arguments); })();",
    "(function () { console.log(typeof arguments, arguments.length); { function arguments(){} } console.log(typeof arguments); })(1, 2);",
    "(function () { var arguments; console.log(typeof arguments); })();",
    "(function () { var arguments = 3; console.log(typeof arguments); })();",
    "function f(){return 1} { function f(){return 2} } console.log(f());",
    "function f(){return 1} console.log(f()); { console.log(f()); function f(){return 2} console.log(f()); }",
    "(function () { switch (1) { case 0: function a(){} case 1: console.log(typeof a); function b(){} } console.log(typeof a, typeof b); })();",
    "(function () { let g = 1; { function g(){} } console.log(typeof g); })();",
    "(function () { { function g(){} } let h = typeof g; console.log(h); })();",
    "(function () { with ({f: 1}) { { function f(){} } console.log(typeof f); } console.log(typeof f); })();",
    "(function (f) { eval('{ function f(){} }'); console.log(typeof f); })(1);",
    "(function f() { eval('var f = 1'); console.log(typeof f); })();",
    "(function f() { eval('{ function f(){return 3} }'); console.log(f()); })();",
    "(function () { { let f = 1; eval('{ function f(){} }'); } console.log(typeof f); })();",
    "(function () { try { throw 1 } catch (f) { eval('{ function f(){} }'); } console.log(typeof f); })();",
    "(function () { try { throw 1 } catch (f) { eval('var f = 2'); console.log(f); } console.log(typeof f); })();",
    "(function () { try { throw 1 } catch ({f}) { try { eval('var f = 2'); } catch (e) { console.log(e.name); } } })();",
    "(function () { eval('{ function f(){} } var x = 1'); console.log(typeof f, delete f, typeof f); })();",
    "(0, eval)('{ function ig(){} }'); console.log(typeof ig, Object.getOwnPropertyDescriptor(globalThis, 'ig').configurable);",
    "eval('let f = 1; { function f(){} }'); console.log(typeof f);",
    "eval('{ let f = 1; { function f(){} } }'); console.log(typeof f);",
    "eval('\"use strict\"; { function f(){} }'); console.log(typeof f);",
    "(function () { 'use strict'; { function f(){} } console.log(typeof f); })();",
    "(function () { if (0) function f(){} console.log(typeof f); if (1) ; else function g(){} console.log(typeof g); })();",
    "(function () { console.log(typeof f); if (1) function f(){return 1} else function f(){return 2} console.log(f()); })();",
    "(function () { let f; if (1) function f(){return 1} console.log(typeof f); })();",
    "(function () { for (var i = 0, a = []; i < 3; i++) { function f(){return i} a.push(f); } console.log(a[0] === a[1], a[2] === f); })();",
    "(function () { { function f(){} f.x = 1; } console.log(f.x); })();",
    "(function () { { function f(){return typeof f} f = 1; } console.log(f()); })();",
    "(function () { { function f(){} } { function f(){return 9} } console.log(f()); })();",
    "(function () { return; { function f(){} } })(); console.log('done');",
    "(function () { console.log(typeof f); return; { function f(){} } })();",
    "new Function('{ function f(){} } console.log(typeof f)')();",
    "(function () { class C { m() { { function f(){} } return typeof f; } } console.log(new C().m()); })();",
    "(function () { class C { static { { function f(){} } console.log(typeof f); } } })();",
    "({ get x() { { function f(){} } return console.log(typeof f); } }).x;",
    "(function* () { { function f(){} } yield console.log(typeof f); })().next();",
    "(async function () { { function f(){} } console.log(typeof f); })();",
    "(function () { { function f(){} var g = f; } console.log(g === f); })();",
    "{ function f(){} var f; }",
    "{ var f; function f(){} }",
    "(function () { { function f(){} } var f; console.log(typeof f); })();",
    "(function () { { function f(){} } var f = 1; console.log(typeof f); })();",
    "(function (a) { { function b(){return a} } console.log(b()); })(7);",
    "(function () { { function b(){return b} } console.log(b() === b); })();",
    "(function () { do function f(){} while(0) })();",
    "(function () { var r = []; { r.push(typeof f); function f(){} r.push(typeof f); } r.push(typeof f); console.log(r.join()); })();",
    "(function () { { async function f(){} } console.log(typeof f); { function* g(){} } console.log(typeof g); })();",
    "(function () { { function f(){} } { async function f(){} } console.log(f.constructor.name); })();",
    "(function () { let x = 1; switch (x) { case 1: { function f(){return x} } } console.log(f()); })();",
    "var o = { f: 5 }; with (o) { { function f(){} } } console.log(typeof o.f, typeof f);",
    "var o = { f: 5 }; with (o) { function f(){} } console.log(typeof o.f, typeof f);",
    "(function () { var f = 1; function g() { { function f(){} } return typeof f; } console.log(g(), typeof f); })();",
    "(function () { { function f(){} } return () => console.log(typeof f); })()();",
    "{ async function f(){} { function f(){} } } console.log(typeof f);",
    "{ function* f(){} { function f(){} } } console.log(typeof f);",
    "{ function f(){} async function f(){} }",
    "{ async function f(){} function f(){} }",
    "{ function* f(){} function f(){} }",
    "{ function f(){} let f; }",
    "{ let f; function f(){} }",
    "switch (0) { case 0: function f(){return 1} case 1: function f(){return 2} } console.log(f());",
    "(function () { 'use strict'; switch (0) { case 0: function f(){} case 1: function f(){} } })();",
    "try { throw 1; } catch (f) { function f(){} }",
    "try { throw 1; } catch ({f}) { function f(){} }",
    "try { throw 1; } catch (f) { if (1) { function f(){} } console.log(typeof f); } console.log(typeof f);",
    "(function () { class f {} { function f(){} } console.log(String(f)); })();",
    "(function () { { class f {} { function f(){} } } console.log(typeof f); })();",
    "(function () { const f = 1; { { { function f(){} } } } console.log(typeof f); })();",
    "(function (f = 1) { { function f(){} } console.log(typeof f); })();",
    "(function (...f) { { function f(){} } console.log(Array.isArray(f)); })(1);",
    "(function ([f]) { { function f(){} } console.log(typeof f); })([1]);",
    "(function (a, a) { { function a(){} } console.log(typeof a); })(1, 2);",
    "(function (g = () => typeof f) { { function f(){} } console.log(g(), typeof f); })();",
    "(function () { function f(){return 1} { function f(){return 2} } console.log(f()); })();",
    "(function () { console.log(f()); { function f(){return 2} } function f(){return 1} console.log(f()); })();",
    "(function () { var g = function f(){ { function f(){return 2} } return f(); }; console.log(g()); })();",
    "(function () { if (1) function f(){} if (1) function f(){return 2} console.log(f()); })();",
    "(function () { while (1) { if (1) function f(){return 'w'} break; } console.log(f()); })();",
    "(function () { a: { function f(){return 'l'} break a; } console.log(f()); })();",
    "(function () { { function f(){return 1} } eval('console.log(f())'); })();",
    "(function () { { function f(){return 1} } console.log(eval('typeof f')); })();",
    "(function () { eval('if (1) function f(){return 4}'); console.log(f()); })();",
    "(function () { eval('switch (1) { case 1: function f(){return 5} }'); console.log(f()); })();",
    "(function () { var f = 1; eval('{ function f(){} }'); console.log(typeof f); })();",
    "(function () { let f = 1; eval('{ function f(){} }'); console.log(typeof f); })();",
    "(function () { const x = eval('{ function f(){} } 5'); console.log(x, typeof f); })();",
    "(function () { return function () { eval('{ function f(){return 6} }'); return f(); }; })()() === 6 && console.log('nested');",
    "(function () { console.log(typeof f); eval('{ function f(){} }'); { console.log(typeof f); } })();",
    "(function () { eval('var arguments = 3'); console.log(arguments); })();",
    "(function () { eval('{ function arguments(){} }'); console.log(typeof arguments); })();",
    "(function (arguments) { { function arguments(){} } console.log(typeof arguments); })(1);",
    "(function () { function arguments(){} console.log(typeof arguments); })();",
    "(function () { let arguments = 1; { function arguments(){} } console.log(typeof arguments); })();",
    "(function () { { let arguments = 1; } console.log(typeof arguments); })();",
    "(function () { for (var arguments in {a: 1}); console.log(arguments); })();",
    "(function () { var arguments; arguments = 5; console.log(arguments); })();",
    "(function () { var x = () => { var arguments; return typeof arguments; }; console.log(x()); })();",
    "(function () { { var arguments; } return () => console.log(typeof arguments); })()();",
    "(function () { var f = 1; { function f(){} } var f; console.log(typeof f); })();",
    "(function () { try { { function f(){} } throw 1; } catch (e) { console.log(typeof f); } finally { { function g(){} } } console.log(typeof g); })();",
    "(function () { for (const k of [1, 2]) { function f(){return k} } console.log(f()); })();",
    "(function () { for (let k = 0; k < 3; k++) { function f(){return k} } console.log(f()); })();",
    "(function () { var f; for (const k of [1, 2]) { if (k === 1) { function f(){return k} } } console.log(f()); })();",
    "(function () { { function f(){} } console.log(Object.keys({f}).join()); })();",
    "(function () { x = typeof f; { function f(){} } console.log(x); var x; })();",
    "var t = 'outer'; (function () { { function t(){} } })(); console.log(t);",
    "function outer(){return 'o'} (function () { console.log(typeof outer); if (0) { function outer(){} } console.log(typeof outer); })();",
];
const mine = new Set(Object.getOwnPropertyNames(globalThis));
programs.forEach((p, i) => {
    try { (0, eval)(p); } catch (e) { console.log(e.name + ': ' + e.message); }
    for (const k of Object.getOwnPropertyNames(globalThis)) if (!mine.has(k)) delete globalThis[k];
});

// within a function
const t = (n, f) => { try { console.log(n, f()); } catch (e) { console.log(n, e.name + ': ' + e.message); } };
t(1, function () { { function f(){return 1} eval('{ function f(){return 2} }'); } return f(); });
t(2, function () { { function f(){return 1} eval('var f = 3'); } return f; });
t(3, function () { { let f = 1; eval('var f = 3'); } return typeof f; });
t(4, function () { try { throw {} } catch ({a = eval('b'), b}) { return 'no'; } });
t(5, function () { try { throw 1 } catch (f) { eval('var f = 2; f = 5'); return f; } });
t(6, function () { try { throw 1 } catch (f) { eval('var f'); return f; } });
t(7, function () { try { throw 1 } catch (f) { eval('function f(){ return 9 }'); return typeof f; } });
t(8, function () { try { throw 1 } catch (f) { eval('function f(){ return 9 }'); } return f(); });
t(9, function () { try { throw 1 } catch (f) { eval('let f = 3'); return f; } });
t(10, function () { { async function f(){} eval('{ function f(){return 2} }'); } return typeof f; });
t(11, function f() { eval('function f(){ return 11 }'); return f(); });
t(12, function f() { eval('var f'); return typeof f; });
t(13, function f() { eval('let f = 1; f = 2'); return typeof f; });
t(14, function f() { 'use strict'; eval('var f = 1'); return typeof f; });
t(15, function f() { { let g = 0; eval('var f = 15'); } return f; });
t(16, function f() { var h = () => { eval('var f = 16'); return f; }; return [h(), typeof f].join(); });
t(17, function f() { eval('var f = 17'); return delete f, typeof f; });
t(18, function () { eval('eval("var q = 18")'); return q; });
t(19, function () { eval('eval("{ function q(){ return 19 } }")'); return q(); });
t(20, function () { try { throw 1 } catch (f) { eval('eval("var f = 20")'); return f; } });
t(21, function (a) { eval('function a(){ return 21 }'); return a(); });
t(22, function (a) { eval('var a = 22'); return a + ',' + arguments[0]; });
t(23, function () { eval('function arguments(){ return 23 }'); return arguments(); });
t(24, function () { return (() => { eval('var arguments = 24'); return arguments; })(); });
t(25, function () { var a = arguments; { function arguments(){} } return a === arguments; });
t(26, function () { arguments = 26; { let x = 1; } return arguments; });
t(27, function () { var arguments = arguments; return typeof arguments; });
t(28, function () { for (let i = 0; i < 1; i++) { eval('{ function i(){} }'); return typeof i; } });
t(29, function () { for (let i = 0; i < 1; i++) { eval('var i'); } });
t(30, function () { switch (1) { case 1: let f = 1; { function f(){} } } return typeof f; });
t(31, function () { { function f(){} } return f.name + f.length + typeof f.prototype; });
t(32, function () { label: { function f(){return 32} } return f(); });
t(33, function (x) { if (x) { function f(){return 'a'} } else { function f(){return 'b'} } return f(); });
t(34, function () { return typeof f; { function f(){} } });
t(35, function () { { f(); function f(){ f = 35; } } return f; });
t(36, function () { { function f(){} f = 36; { function f(){} } } return typeof f; });
t(37, function () { eval('{ let z = 1; { function z(){} } }'); return typeof z; });
t(38, function () { eval('try { throw 1 } catch (z) { { function z(){} } }'); return typeof z; });
t(39, function () { eval('var f = 1; { function f(){} }'); return typeof f; });
t(40, function () { eval('function f(){ return 1 } { function f(){ return 40 } }'); return f(); });
