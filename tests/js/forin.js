// for-in: a proxy's traps, keys deleted, added and hidden before their turn, prototypes
const log = [];
const H = (name, extra) => new Proxy({}, { get(t, k) { return (extra && extra[k]) || ((...a) => { log.push(name + '.' + k + (typeof a[1] === 'string' ? ' ' + a[1] : '')); return Reflect[k](...a); }); } });
const run = (label, o) => { log.length = 0; const ks = []; let e = ''; try { for (const k in o) ks.push(k); } catch (x) { e = ' threw ' + x; } console.log(label + ': [' + ks.join() + ']' + e + ' | ' + log.join(' ')); };
const base = { b1: 1, b2: 2 };
const mid = Object.create(base, { m: { value: 1, enumerable: true }, hid: { value: 1 }, b1: { value: 5, enumerable: false } });
run('proxy', new Proxy({ a: 1, 2: 1, [Symbol()]: 1 }, H('p')));
run('proxy over a prototype', new Proxy(Object.assign(Object.create(base), { a: 1 }), H('p')));
run('proxy over a prototype with hidden names', new Proxy(mid, H('p')));
run('a prototype that is a proxy', Object.assign(Object.create(new Proxy({ x: 1, y: 2 }, H('p'))), { a: 1, x: 3 }));
run('a prototype that is a proxy over a prototype', Object.assign(Object.create(new Proxy(mid, H('p'))), { a: 1 }));
run('proxy of a proxy', new Proxy(new Proxy(mid, H('in')), H('out')));
run('ownKeys trap', new Proxy({ a: 1, b: 2 }, H('p', { ownKeys: () => ['b', 'a', 'z'] })));
run('descriptor trap', new Proxy({ a: 1, b: 2 }, H('p', { getOwnPropertyDescriptor: (t, k) => k === 'a' ? undefined : { value: 1, enumerable: true, configurable: true } })));
run('getPrototypeOf trap', new Proxy({ a: 1 }, H('p', { getPrototypeOf: () => ({ g: 1, a: 2 }) })));
run('getPrototypeOf trap null', new Proxy(Object.assign(Object.create(base), { a: 1 }), H('p', { getPrototypeOf: () => null })));
run('ownKeys throws', new Proxy({ a: 1 }, { ownKeys() { throw new RangeError('no'); } }));
run('getPrototypeOf throws', new Proxy({ a: 1 }, { getPrototypeOf() { throw new RangeError('no'); } }));
run('no traps', new Proxy(Object.assign(Object.create(mid), { a: 1 }), {}));
run('array', new Proxy([1, 2], {}));
run('hidden own over a prototype', new Proxy(Object.create({ q: 1, w: 1 }, { q: { value: 1 } }), {}));
const r = Proxy.revocable({}, {}); r.revoke(); run('revoked', r.proxy);
{ const o = { a: 1, b: 2, c: 3 }, ks = []; const p = new Proxy(o, H('p')); log.length = 0; for (const k in p) { ks.push(k); delete o.b; } console.log('deleted meanwhile: ' + ks + ' | ' + log.join(' ')); }
{ const pr = { u: 1, v: 2 }; const p = new Proxy(Object.assign(Object.create(pr), { a: 1 }), {}), ks = []; for (const k in p) { ks.push(k); delete pr.v; } console.log('deleted up the prototypes: ' + ks); }
{ class K { static s = 1; } K.prototype.kp = 1; const ks = []; for (const k in new Proxy(new K(), {})) ks.push(k); console.log('an instance: ' + ks); }
{ let n = 0; for (const k in new Proxy(function f() { }, {})) n++; console.log('a function: ' + n); }
{
const r = (l, f) => { let o; try { o = f(); } catch (e) { o = String(e); } console.log(l + ': ' + o); };
r('later key deleted', () => { const o = { a: 1, b: 2, c: 3 }, ks = []; for (const k in o) { ks.push(k); delete o.b; } return ks; });
r('own key deleted', () => { const o = { a: 1, b: 2, c: 3 }, ks = []; for (const k in o) { ks.push(k); delete o[k]; } return ks; });
r('index deleted', () => { const o = [1, 2, 3], ks = []; for (const k in o) { ks.push(k); delete o[1]; } return ks; });
r('length cut', () => { const o = [1, 2, 3], ks = []; for (const k in o) { ks.push(k); o.length = 2; } return ks; });
r('added', () => { const o = { a: 1 }, ks = []; for (const k in o) { ks.push(k); o.z = 1; o.y = 1; } return ks; });
r('a prototype key deleted', () => { const p = { x: 1, y: 1 }, o = Object.create(p), ks = []; o.a = 1; for (const k in o) { ks.push(k); delete p.y; } return ks; });
r('deleted and added again', () => { const o = { a: 1, b: 2, c: 3 }, ks = []; for (const k in o) { ks.push(k); delete o.b; o.b = 1; } return ks; });
r('made not enumerable', () => { const o = { a: 1, b: 2, c: 3 }, ks = []; for (const k in o) { ks.push(k); Object.defineProperty(o, 'b', { enumerable: false }); } return ks; });
r('own hides after', () => { const p = { x: 1, y: 1 }, o = Object.create(p), ks = []; o.a = 1; for (const k in o) { ks.push(k); Object.defineProperty(o, 'y', { value: 1, configurable: true }); } return ks; });
r('string object', () => { const o = new String('abc'), ks = []; o.p = 1; o.q = 1; for (const k in o) { ks.push(k); delete o.q; } return ks; });
r('typed array', () => { const o = new Uint8Array(3), ks = []; o.p = 1; o.q = 1; for (const k in o) { ks.push(k); delete o.q; } return ks; });
r('array props', () => { const o = [1, 2], ks = []; o.p = 1; o.q = 1; for (const k in o) { ks.push(k); delete o.q; } return ks; });
r('null proto', () => { const o = Object.assign(Object.create(null), { a: 1, b: 1 }), ks = []; for (const k in o) { ks.push(k); delete o.b; } return ks; });
r('prototype replaced', () => { const p = { x: 1, y: 1 }, o = Object.create(p), ks = []; o.a = 1; for (const k in o) { ks.push(k); Object.setPrototypeOf(o, { x: 1 }); } return ks; });
r('arguments', () => { return (function () { const ks = []; for (const k in arguments) { ks.push(k); delete arguments[1]; } return ks; })(1, 2, 3); });
r('dictionary', () => { const o = {}, ks = []; for (let i = 0; i < 2000; i++) o['k' + i] = i; delete o.k5; for (const k in o) { if (ks.length < 3 || k === 'k1999' || k === 'k1998') ks.push(k); delete o.k1999; } return ks; });
r('getter', () => { const o = { get a() { return 1; }, get b() { return 2; } }, ks = []; for (const k in o) { ks.push(k); delete o.b; } return ks; });
r('while in a function', () => { const o = { a: 1, b: 2, c: 3, d: 4 }; const out = []; const f = (k) => { out.push(k); if (k === 'a') { delete o.b; delete o.c; } }; for (const k in o) f(k); return out; });
}
