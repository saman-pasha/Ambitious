// a stack's frames: the names of methods held under other names
const tp = () => { const l = new Error('m').stack.split('\n'); return l[2].trim().replace(/(file:\/\/)?\/[^ ():]*\/([^\/ ()]*)/g, '$2').replace(/:\d+:\d+/, ''); };
class Foo { Foo() { return tp(); } Fo() { return tp(); } FooFoo() { return tp(); } get Bar() { return tp(); } }
const f = new Foo(); console.log(f.Foo(), '|', f.Fo(), '|', f.FooFoo());
{ const o = { Object() { return tp(); }, Obj() { return tp(); }, Objects() { return tp(); } }; console.log(o.Object(), '|', o.Obj(), '|', o.Objects()); }
{ const o = { k: function Object() { return tp(); } }; console.log(o.k()); }
{ const o = { k: function Foo() { return tp(); } }; console.log(o.k()); }
{ const a = []; a.Array = function () { return tp(); }; console.log(a.Array()); a.z = function Array() { return tp(); }; console.log(a.z()); }
{ class B { static B() { return tp(); } static Function() { return tp(); } static q() { return tp(); } } console.log(B.B(), '|', B.Function(), '|', B.q()); }
{ class B { static name = 'KK'; static B() { return tp(); } static KK() { return tp(); } static Function() { return tp(); } } console.log(B.B(), '|', B.KK(), '|', B.Function()); }
{ class A1 { constructor() { this.r = tp(); } } class A2 extends A1 { A2() { return tp(); } A1() { return tp(); } } const x = new A2(); console.log(x.r, '|', x.A2(), '|', x.A1()); }
{ console.log((function String() { return tp(); }).call('x'), '|', (function Number() { 'use strict'; return tp(); }).call(5)); }
{ const o = { 'a.b'() { return tp(); }, 'Object.b'() { return tp(); }, 'Object b'() { return tp(); } }; for (const k of Object.keys(o)) console.log(o[k]()); }
{ class Foo2 { 'Foo2.a'() { return tp(); } 'Foo2 a'() { return tp(); } } const x = new Foo2(); console.log(x['Foo2.a'](), '|', x['Foo2 a']()); }
