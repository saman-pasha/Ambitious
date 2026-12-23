// super in a method put into another literal or class, or read out of its own
const t = (n, f) => { let r; try { r = f(); r = typeof r === 'string' ? r : JSON.stringify(r); } catch (e) { r = e.constructor.name + ': ' + e.message; } console.log(n + ': ' + r); };
const base = { hi() { return 'base'; } }, other = { hi() { return 'other'; } };
t('a method put in a literal', () => { const o = { __proto__: base, m() { return super.hi(); } }; const p = { __proto__: other, a: o.m, ['b']: o.m, ...{ c: o.m } }; return o.m() + p.a() + p.b() + p.c(); });
t('a class method put in a literal', () => { class A { hi() { return 'A'; } } class B extends A { m() { return super.hi(); } } const b = new B(); const p = { __proto__: other, a: b.m }; return b.m() + p.a(); });
t('a method as a field', () => { class A { hi() { return 'A'; } } class B extends A { m() { return super.hi(); } } class C { x = B.prototype.m; ['y'] = B.prototype.m; hi() { return 'C'; } static z = B.prototype.m; } const c = new C(); return new B().m() + c.x() + c.y() + C.z(); });
t('a getter of another', () => { const o = { __proto__: base, get g() { return super.hi(); } }; const g = Object.getOwnPropertyDescriptor(o, 'g').get; const p = { __proto__: other, g }; return o.g + p.g(); });
t('arrow in a method', () => { const o = { __proto__: base, m() { return () => super.hi(); } }; const a = o.m(); const p = { __proto__: other, a }; return a() + p.a(); });
t('a method in an array and a shorthand', () => { const o = { __proto__: base, m() { return super.hi(); } }; const { m } = o; const p = { __proto__: other, m }; return p.m() + o.m(); });
t('assigned', () => { const o = { __proto__: base, m() { return super.hi(); } }; const p = { __proto__: other }; p.m = o.m; return p.m() + o.m(); });
t('super property set', () => { const o = { __proto__: base, m() { super.z = 5; return this.z; } }; return o.m() + JSON.stringify(Object.keys(o)); });
t('generator and async methods', () => { const o = { __proto__: base, *g() { yield super.hi(); }, async a() { return super.hi(); } }; const p = { __proto__: other, g: o.g }; return [...o.g()] + '' + [...p.g()]; });
t('static method taken', () => { class A { static hi() { return 'sA'; } } class B extends A { static m() { return super.hi(); } } class C { static hi() { return 'sC'; } static n = B.m; } return B.m() + C.n(); });
