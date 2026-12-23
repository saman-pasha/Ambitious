// super() in arrow functions and evals of a derived constructor
class P { constructor() { this.p = 1; } }
const t = (f) => { try { console.log(JSON.stringify(f())); } catch (e) { console.log(String(e)); } };
t(() => { class C1 extends P { constructor() { var a = () => super(); a(); this.q = 2; } } return new C1(); });
t(() => { class C1 extends P { constructor() { var a = () => super(); a(); a(); } } return new C1(); });
t(() => { class C1 extends P { constructor() { (() => { super(); })(); } } return new C1(); });
t(() => { class C1 extends P { constructor() { return (() => { super(); return this; })(); } } return new C1(); });
t(() => { class C1 extends P { constructor() { var a = () => (() => super())(); a(); } } return new C1(); });
t(() => { class C1 extends P { constructor() { eval('super()'); this.w = 1; } } return new C1(); });
globalThis.Q = class Q { };
t(() => (0, eval)('class C4 extends Q { constructor() { var a = () => super(); a(); this.z = 3; } } JSON.stringify(new C4())'));
t(() => (0, eval)('class C1 extends Q { constructor() { var a = () => super(); a(); a(); } } new C1'));
t(() => (0, eval)('class C1 extends Q { constructor() { this.z = 3; } } new C1'));
t(() => (0, eval)('class C1 extends Q { constructor() { super(); this.z = 3; } } new C1'));
t(() => { class C1 extends P { constructor() { var a = () => super(); a(); a(); } } return new C1(); });
t(() => { var { a = () => 1, b = function () { }, c = class { }, d: e = () => 1 } = {}; return [a.name, b.name, c.name, e.name]; });
t(() => { var [a = () => 1, b = function () { }] = []; return [a.name, b.name]; });
t(() => { var a, b; ({ a = () => 1, b = function () { } } = {}); return [a.name, b.name]; });
t(() => { var a, b, o = {}; ({ a: o.x = () => 1, b: o.y = function () { } } = {}); return [o.x.name, o.y.name]; });
t(() => (function (a = () => 1, { b = () => 1 } = {}) { return [a.name, b.name]; })());
t(() => { var a; (a) = () => 1; var b; (b) ??= () => 1; let c; c ??= () => 1; let d; d ||= function () { }; let e = 1; e &&= () => 1; return [a.name, b.name, c.name, d.name, e.name]; });
t(() => { var o = {}; o.x = () => 1; o['y'] = () => 1; return [o.x.name, o.y.name]; });
