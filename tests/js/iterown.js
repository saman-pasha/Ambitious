// iterators of a script's own on arrays, Maps, Sets, strings and typed arrays, and on their prototypes
const t = (n, f) => { let r; try { r = f(); r = JSON.stringify(r, (k, v) => v === undefined ? '<u>' : v); } catch (e) { r = String(e); } console.log(n + ' => ' + r); };
const all = (o) => { const r = []; for (const x of o) r.push(x); const [p, q] = o; return [r, [...o], [p, q], Array.from(o), Math.max(...[...o].filter((x) => typeof x === 'number')), (function (...a) { return a; })(...o)]; };
class A extends Array { *[Symbol.iterator]() { for (let i = this.length; i--;) yield this[i]; } }
class M extends Map { *[Symbol.iterator]() { yield 'm'; } }
class S extends Set { [Symbol.iterator]() { return [7, 8][Symbol.iterator](); } }
class U extends Uint8Array { *[Symbol.iterator]() { yield 5; } }
class St extends String { *[Symbol.iterator]() { yield 's'; } }
t('subclass of Array', () => all(A.of(1, 2, 3)));
t('subclass of Map', () => all(new M([[1, 2]])));
t('subclass of Set', () => all(new S([1, 2])));
t('subclass of Uint8Array', () => all(new U([1, 2])));
t('subclass of String', () => all(new St('ab')));
t('own of an array', () => { const a = [1, 2]; a[Symbol.iterator] = function* () { yield 9; }; return all(a); });
t('own defined', () => { const a = new Set([1, 2]); Object.defineProperty(a, Symbol.iterator, { value: function* () { yield 9; } }); return all(a); });
t('own null', () => { const a = [1, 2]; a[Symbol.iterator] = null; return [...a]; });
t('own undefined', () => { const a = [1, 2]; a[Symbol.iterator] = undefined; return [...a]; });
t('own number', () => { const a = [1, 2]; a[Symbol.iterator] = 5; for (const x of a); });
t('arguments own', () => (function () { arguments[Symbol.iterator] = function* () { yield 3; }; return [...arguments]; })(1, 2));
t('arguments', () => (function () { return [...arguments]; })(1, 2));
t('prototype replaced', () => { const a = [1, 2]; Object.setPrototypeOf(a, { *[Symbol.iterator]() { yield 4; } }); return [...a]; });
t('prototype null', () => { const a = [1, 2]; Object.setPrototypeOf(a, null); return [...a]; });
t('a Map of null prototype', () => { const a = new Map([[1, 2]]); Object.setPrototypeOf(a, null); return [...a]; });
t('new Map of one', () => { const a = [[1, 2]]; a[Symbol.iterator] = function* () { yield [3, 4]; }; return [...new Map(a)]; });
t('new Set of one', () => { const a = [1, 2]; a[Symbol.iterator] = function* () { yield 4; }; return [...new Set(a)]; });
t('new Set of a Set', () => [...new Set(new S([1, 2]))]);
t('new Uint8Array of one', () => { const a = [1, 2]; a[Symbol.iterator] = function* () { yield 4; }; return [...new Uint8Array(a)]; });
t('Object.fromEntries', () => { const a = [[1, 2]]; a[Symbol.iterator] = function* () { yield ['k', 4]; }; return Object.fromEntries(a); });
t('an array iterator with an own one', () => { const i = [1, 2][Symbol.iterator](); i[Symbol.iterator] = function* () { yield 6; }; return [...i]; });
t('a generator with an own one', () => { const i = (function* () { yield 1; })(); i[Symbol.iterator] = function* () { yield 6; }; return [...i]; });
t('a map iterator', () => [...new Map([[1, 2]]).entries()]);
t('yield*', () => { const a = [1, 2]; a[Symbol.iterator] = function* () { yield 9; }; return [...(function* () { yield* a; })()]; });
t('Array.prototype changed', () => { const o = Array.prototype[Symbol.iterator]; Array.prototype[Symbol.iterator] = function* () { yield 'ap'; }; try { const [p] = [1, 2], r = []; for (const x of [1, 2]) r.push(x); return [p, r[0], r.length]; } finally { Array.prototype[Symbol.iterator] = o; } });
t('and back', () => { const [p] = [1, 2]; return [p, ...[3, 4]]; });
t('Map.prototype deleted', () => { const o = Map.prototype[Symbol.iterator]; delete Map.prototype[Symbol.iterator]; try { return [...new Map([[1, 2]])]; } finally { Object.defineProperty(Map.prototype, Symbol.iterator, { value: o, configurable: true, writable: true }); } });
t('String.prototype changed', () => { const o = String.prototype[Symbol.iterator]; String.prototype[Symbol.iterator] = function* () { yield 'sp'; }; try { return [...'ab']; } finally { String.prototype[Symbol.iterator] = o; } });
t('a number with one', () => { Number.prototype[Symbol.iterator] = function* () { for (let i = 0; i < this; i++) yield i; }; try { return [...3]; } finally { delete Number.prototype[Symbol.iterator]; } });
t('an array iterator next changed', () => { const P = Object.getPrototypeOf([][Symbol.iterator]()), n = P.next; P.next = function () { const r = n.call(this); if (!r.done) r.value = 'n' + r.value; return r; }; try { return [...[1, 2]]; } finally { P.next = n; } });
t('a map iterator next changed', () => { const P = Object.getPrototypeOf(new Map()[Symbol.iterator]()), n = P.next; P.next = function () { const r = n.call(this); if (!r.done) r.value = 'n' + r.value; return r; }; try { return [...new Map([[1, 2]])]; } finally { P.next = n; } });
t('a generator next changed', () => { const g = (function* () { yield 1; yield 2; })(); g.next = () => ({ done: true }); return [...g]; });
t('a generator prototype next changed', () => { function* f() { yield 1; } f.prototype.next = () => ({ done: true }); return [...f()]; });
