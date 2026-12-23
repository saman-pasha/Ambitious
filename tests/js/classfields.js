// class fields defined over properties that are there: hidden, fixed, accessors, elements, on what super() gave back
const t = (n, f) => { let r; try { r = f(); r = typeof r === 'string' ? r : JSON.stringify(r); } catch (e) { r = e.constructor.name + ': ' + e.message; } console.log(n + ': ' + r); };
const d = (o, k) => { const x = Object.getOwnPropertyDescriptor(o, k); return x && (x.get || x.set ? 'accessor ' : String(x.value) + ' ') + (x.writable ? 'w' : '-') + (x.enumerable ? 'e' : '-') + (x.configurable ? 'c' : '-'); };
t('static name', () => { class C { static name = 'x'; } return d(C, 'name') + ' ' + Object.keys(C); });
t('static length', () => { class C { static length = 7; } return d(C, 'length') + ' ' + Object.keys(C); });
t('static [name]', () => { class C { static ['name'] = 'x'; } return d(C, 'name'); });
t('static method then field', () => { class C { static m() { } static m = 1; } return d(C, 'm') + ' ' + Object.keys(C); });
t('static field then block', () => { class C { static m = 1; static { Object.defineProperty(this, 'n', { value: 2 }); } static n = 3; } return d(C, 'n'); });
t('static getter then field', () => { class C { static get m() { return 1; } static m = 2; } return d(C, 'm'); });
t('static name method', () => { class C { static name() { } } return typeof C.name + d(C, 'name').slice(-3); });
t('static name getter', () => { class C { static get name() { return 'got'; } } return C.name + ' ' + d(C, 'name'); });
class B { constructor(o) { return o; } }
class F extends B { x = 1; ['y'] = 2; }
t('over a hidden one', () => { const o = Object.defineProperty({}, 'x', { value: 5, configurable: true }); new F(o); return d(o, 'x') + ' ' + d(o, 'y'); });
t('over a fixed one', () => { const o = Object.defineProperty({}, 'x', { value: 5 }); new F(o); return d(o, 'x'); });
t('over a fixed computed one', () => { const o = Object.defineProperty({}, 'y', { value: 5 }); new F(o); return d(o, 'y'); });
t('over a fixed writable one', () => { const o = Object.defineProperty({}, 'x', { value: 5, writable: true, enumerable: true }); new F(o); return d(o, 'x'); });
t('over a getter', () => { const o = { get x() { return 1; } }; new F(o); return d(o, 'x'); });
t('over a fixed getter', () => { const o = Object.defineProperty({}, 'x', { get() { } }); new F(o); return d(o, 'x'); });
t('over a deleted one', () => { const o = { x: 1, z: 2 }; delete o.x; new F(o); return Object.keys(o).join(); });
t('literal twice', () => { const o = { a: 1, get b() { return 1; }, b: 2, a: 3 }; return d(o, 'a') + d(o, 'b') + Object.keys(o); });
t('literal getter last', () => { const o = { b: 2, a: 1, get b() { return 1; } }; return d(o, 'b') + Object.keys(o); });
t('array length field', () => { class G extends B { length = 1; } const a = [1, 2, 3]; new G(a); return a.length + d(a, 'length'); });
t('array element field', () => { class G extends B { 0 = 'z'; 5 = 'five'; } const a = [1, 2, 3]; new G(a); return a; });
t('typed element field', () => { class G extends B { 0 = 300; } const a = new Uint8Array(2); new G(a); return [...a]; });
t('typed element field out', () => { class G extends B { 9 = 300; } const a = new Uint8Array(2); new G(a); return [...a]; });
t('string wrapper field', () => { class G extends B { 0 = 'z'; } new G(new String('ab')); return 'fine'; });
t('string wrapper length', () => { class G extends B { length = 3; } new G(new String('ab')); return 'fine'; });
t('function name field', () => { class G extends B { name = 'z'; } const f = function q() { }; new G(f); return f.name + d(f, 'name'); });
t('function prototype field', () => { class G extends B { prototype = 1; } const f = function q() { }; new G(f); return d(f, 'prototype'); });
t('class prototype computed static', () => { class C { static ['prototype'] = 1; } return 'fine'; });
t('private twice', () => { class G extends B { #p = 1; } const o = {}; new G(o); new G(o); return 'fine'; });
t('private method twice', () => { class G extends B { #p() { } } const o = {}; new G(o); new G(o); return 'fine'; });
t('private on a proxy', () => { class G extends B { #p = 1; static r(o) { return o.#p; } } const p = new Proxy({}, {}); new G(p); return G.r(p); });
t('private on a frozen one', () => { class G extends B { #p = 1; static r(o) { return o.#p; } } const p = Object.freeze({}); new G(p); return G.r(p); });
t('regexp lastIndex field', () => { class G extends B { lastIndex = 5; } const r = /a/g; new G(r); return d(r, 'lastIndex'); });
t('arguments field', () => { class G extends B { 0 = 'z'; length = 9; } const a = (function () { return arguments; })(1, 2); new G(a); return a[0] + a.length; });
