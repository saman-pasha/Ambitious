// a class's fields: one site, objects of many shapes
const t = (n, f) => { let r; try { r = f(); r = typeof r === 'string' ? r : JSON.stringify(r, (k, v) => v === undefined ? 'u' : v); } catch (e) { r = e.constructor.name + ': ' + e.message; } console.log(n + ': ' + r); };
class A { a = 1; b = 2; }
class B extends A { c = 3; a = 4; }
t('plain', () => { const r = []; for (let i = 0; i < 4; i++) r.push(new A(), new B()); return r; });
t('keys', () => Object.keys(new B()).join());
t('descriptors', () => Object.getOwnPropertyDescriptors(new B()));
class Give { constructor(o) { return o; } }
class F extends Give { x = 1; y = 'y'; }
t('given objects', () => { const p = {}; const os = [{}, {}, { z: 1 }, { x: 0 }, Object.create(p), Object.create(p), Object.create(null), []]; for (let i = 0; i < 2; i++) for (const o of os) new F(o); return os.map(o => Object.keys(o) + '/' + Object.values(o)); });
t('given twice', () => { const o = {}; new F(o); o.x = 'w'; new F(o); return o; });
t('given frozen', () => { new F({}); return new F(Object.freeze({})); });
t('given sealed', () => { const o = Object.preventExtensions({ x: 0 }); new F({}); try { new F(o); } catch (e) { return [e.message, o]; } });
t('given with a setter', () => { let n = 0; const o = Object.create({ set x(v) { n++; } }); new F({}); new F(o); return [n, Object.keys(o)]; });
t('given with its own accessor', () => { let n = 0; const o = { set x(v) { n++; } }; new F(o); return [n, o]; });
t('given a function', () => { const o = () => 1; new F(o); return [Object.keys(o), o.x]; });
t('given a proxy', () => { const log = []; const o = new Proxy({}, { defineProperty(q, k, d) { log.push(String(k), JSON.stringify(d)); return Reflect.defineProperty(q, k, d); }, set() { log.push('set'); return true; } }); new F({}); new F(o); return log; });
t('deleted and made again', () => { const o = {}; new F(o); delete o.x; new F(o); return [Object.keys(o), o]; });
t('a prototype', () => { const P = {}; const c = Object.create(P); const seen = [c.x, c.x]; new F({}); new F(P); return [seen, c.x, c.y, Object.keys(c)]; });
t('a read cached before', () => { const P = {}, c = Object.create(P), get = o => o.x; const r = [get(c), get(c), get(c)]; new F(P); r.push(get(c)); return r; });
class Named { length = 5; name = 'n'; prototype = 1; constructor2 = 2; ['comp' + 1] = 3; 0 = 'zero'; 'q r' = 's'; }
t('names', () => [new Named(), new Named(), Object.keys(new Named())]);
class Arr extends Array { length = 2; first = 'f'; }
t('an array\'s length', () => { const a = new Arr(5); const b = new Arr(1, 2, 3); return [a.length, b.length, b.first, Object.keys(b), JSON.stringify(b)]; });
class Arr2 extends Array { 0 = 'zero'; 7 = 'seven'; }
t('an array\'s elements', () => { const a = new Arr2(), b = new Arr2(1, 2, 3); return [a.length, b.length, b[0], b[7], Object.keys(b)]; });
class E extends Error { message = 'own'; code = 7; stack = 's'; }
t('an error\'s', () => { const e = new E('m'), g = new E('n'); return [e.message, e.code, e.stack, Object.keys(e), String(g)]; });
class M extends Map { size2 = 1; get2 = this.get(1); }
t('a map\'s', () => [new M([[1, 'x']]).get2, new M().size2, Object.keys(new M())]);
class S { static a = 1; static b = S.a + 1; static ['c'] = this.b + 1; static name = 'nm'; static length = 9; }
t('static', () => [S.a, S.b, S.c, S.name, S.length, Object.keys(S)]);
t('static prototype', () => { const k = 'prototype'; return class { static [k] = 1; }; });
class Fn { f = () => 1; g = function () { }; h = class { }; ['i' + 1] = () => 2; #p = () => 3; pn() { return this.#p.name; } }
t('names of functions', () => { const o = new Fn(); return [o.f.name, o.g.name, o.h.name, o.i1.name, o.pn()]; });
t('many shapes', () => { let s = ''; for (let i = 0; i < 40; i++) { const o = {}; o['k' + i % 7] = i; new F(o); s += Object.keys(o).length + (o.x === 1 && o.y === 'y' ? '' : '!'); } return s; });
t('many fields', () => { const body = Array.from({ length: 60 }, (_, i) => 'f' + i + ' = ' + i).join('; '); const C = eval('(class { ' + body + ' })'); let n = 0; for (let i = 0; i < 5; i++) { const o = new C(); n += Object.keys(o).length + o.f59 + o.f0; } return n; });
