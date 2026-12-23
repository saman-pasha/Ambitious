// a stack's frames: functions, methods, constructors, accessors, arrows, by what they are called on
const cut = (s) => { const o = []; for (const x of String(s).split('\n').slice(1)) { if (/ MAIN /.test(x)) break; o.push(x.replace(/(file:\/\/)?\/[^ ():]*\/([^\/ ()]*)/g, '$2').trim()); } return o.join(' | '); }; (function MAIN() {
const show = (l, e) => console.log(l + ': ' + cut(e.stack));
const E = () => new Error('e');
function f() { return new Error('e'); }
show('plain', f());
show('plain sloppy call', (0, f)());
show('call undefined', f.call(undefined));
show('call null', f.call(null));
show('call obj', f.call({}));
show('call array', f.call([]));
show('call num', f.call(1));
show('call str', f.call('x'));
show('call bool', f.call(true));
show('call sym', f.call(Symbol()));
show('call big', f.call(1n));
show('call fn', f.call(function g() {}));
show('call globalThis', f.call(globalThis));
show('call null proto', f.call(Object.create(null)));
show('call Map', f.call(new Map()));
show('call Date', f.call(new Date()));
show('call regexp', f.call(/x/));
show('call err', f.call(new TypeError()));
show('call arguments', f.call((function () { return arguments; })()));
show('call promise', f.call(Promise.resolve()));
show('call proxy', f.call(new Proxy({}, {})));
show('call math', f.call(Math));
show('call json', f.call(JSON));
show('call generator', f.call((function* () {})()));
show('call u8', f.call(new Uint8Array()));
function s() { 'use strict'; return new Error('e'); }
show('strict plain', s());
show('strict call undefined', s.call(undefined));
show('strict call null', s.call(null));
show('strict call obj', s.call({}));
show('strict call num', s.call(1));
show('strict call str', s.call('x'));
show('strict call bool', s.call(true));
show('strict call sym', s.call(Symbol()));
show('strict call big', s.call(1n));
show('strict call globalThis', s.call(globalThis));
const o = { f, g: f, m() { return new Error('e'); }, n: function () { return new Error('e'); }, p: () => new Error('e'), get q() { return new Error('e'); }, set r(v) { this.e = new Error('e'); }, ['comp' + 1]() { return new Error('e'); }, 'with space'() { return new Error('e'); }, 5() { return new Error('e'); }, [Symbol('sy')]() { return new Error('e'); }, [Symbol.iterator]() { return new Error('e'); } };
show('o.f', o.f());
show('o.g', o.g());
show('o.m', o.m());
show('o.n', o.n());
show('o.p', o.p());
show('o.q', o.q);
o.r = 1; show('o.r', o.e);
show('o.comp1', o.comp1());
show('o.with space', o['with space']());
show('o[5]', o[5]());
show('o[sym]', o[Object.getOwnPropertySymbols(o)[0]]());
show('o[Symbol.iterator]', o[Symbol.iterator]());
const o2 = Object.create(o); show('child m', o2.m()); show('child g', o2.g());
const mm = o.m; show('detached', mm()); show('detached call other', mm.call({ zz: mm })); show('detached two', mm.call({ zz: mm, yy: mm })); 
class A { constructor() { this.e = new Error('e'); } m() { return new Error('e'); } static s() { return new Error('e'); } get g() { return new Error('e'); } set g(v) { this.e = new Error('e'); } static get sg() { return new Error('e'); } #p() { return new Error('e'); } pm() { return this.#p(); } static #sp() { return new Error('e'); } static spm() { return A.#sp(); } fld = new Error('e'); arrow = () => new Error('e'); static sf = new Error('e'); static { this.blk = new Error('e'); } fn = function () { return new Error('e'); }; [Symbol.toPrimitive]() { return new Error('e'); } get #pg() { return new Error('e'); } rpg() { return this.#pg; } }
class B extends A { constructor() { super(); this.e2 = new Error('e'); } m2() { return super.m(); } static s2() { return super.s(); } }
show('new A', new A().e); show('A.m', new A().m()); show('A.s', A.s()); show('A.g', new A().g); { const a = new A(); a.g = 1; show('A set g', a.e); } show('A.sg', A.sg); show('A.#p', new A().pm()); show('A.#sp', A.spm()); show('A.fld', new A().fld); show('A.arrow', new A().arrow()); show('A.sf', A.sf); show('A.blk', A.blk); show('A.fn', new A().fn()); show('A toprim', new A()[Symbol.toPrimitive]()); show('A #pg', new A().rpg());
show('new B e', new B().e); show('new B e2', new B().e2); show('B.m', new B().m()); show('B.m2', new B().m2()); show('B.s', B.s()); show('B.s2', B.s2()); show('B.fld', new B().fld);
})();
