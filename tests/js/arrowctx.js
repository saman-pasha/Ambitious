// this, super and new.target in arrow functions and evals, before and after super()
const t = (f) => { try { console.log(JSON.stringify(f())); } catch (e) { console.log(String(e)); } };
class P { constructor() { this.p = 1; } get g() { return 'g' + this.p; } m() { return 'm' + this.p; } }
t(() => { class C extends P { constructor() { var a = () => this; super(); this.ok = a() === this; } } return new C(); });
t(() => { class C extends P { constructor() { var a = () => this; a(); super(); } } return new C(); });
t(() => { class C extends P { constructor() { var a = () => super.g; super(); this.r = a(); } } return new C(); });
t(() => { class C extends P { constructor() { var a = () => super.m(); super(); this.r = a(); } } return new C(); });
t(() => { class C extends P { constructor() { var a = () => eval('this'); super(); this.ok = a() === this; } } return new C(); });
t(() => { class C extends P { constructor() { var a = () => eval('super()'); a(); this.ok = 1; } } return new C(); });
t(() => { function F() { this.nt = (() => new.target === F)(); } return new F(); });
t(() => { class C extends P { constructor() { super(); this.nt = (() => new.target === C)(); } } return new C(); });
t(() => { function F() { this.nt = eval('new.target === F'); } return new F(); });
t(() => { class C extends P { f = 5; constructor() { var a = () => super(); a(); } } return new C(); });
t(() => { class C extends P { #q = 5; constructor() { var a = () => super(); a(); this.z = this.#q; } } return new C(); });
t(() => { class C extends P { constructor(a = () => super()) { a(); this.z = 1; } } return new C(); });
t(() => { class C extends P { constructor(a = super()) { this.z = 1; } } return new C(); });
t(() => { class C extends P { constructor() { try { (() => { throw super(); })(); } catch (e) { this.same = e === this; } } } return new C(); });
t(() => { class C extends P { constructor() { var a = () => super(); a(); return undefined; } } return new C(); });
t(() => { class C extends P { constructor() { var a = () => super(); } } return new C(); });
t(() => { class C extends P { constructor() { [1].forEach(() => super()); this.z = 2; } } return new C(); });
t(() => { class C extends P { constructor() { var a = async () => { super(); }; a(); this.z = 2; } } return new C(); });
t(() => { class C extends P { constructor() { var a = () => super(); a(); this.m2 = super.m(); } } return new C(); });
t(() => { class C extends P { constructor() { super(); this.v = (() => ({ get z() { return this === undefined; } }).z)(); } } return new C(); });
