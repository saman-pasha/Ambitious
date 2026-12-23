// typed arrays' from, of and set, by subclasses too
function t(n, f) { let r; try { r = f(); r = r && r.join ? r.constructor.name + ' ' + r.join() : String(r); } catch (e) { const s = String(e && e.stack).split('\n'); r = s[0] + ' | ' + (s[1] || '').trim().replace(/\/\S*\//, ''); } console.log(n + ' => ' + r); }
t('ctor it5', () => new Uint8Array({ [Symbol.iterator]: 5 }));
t('ctor it null', () => new Uint8Array({ [Symbol.iterator]: null, length: 2, 0: 7 }));
t('ctor it obj', () => new Uint8Array({ [Symbol.iterator]: {} }));
t('ctor null', () => new Uint8Array(null));
t('ctor set', () => new Uint8Array(new Set([1, 2])));
t('set set', () => { const u = new Uint8Array(4); u.set(new Set([1, 2])); return u; });
t('set it', () => { const u = new Uint8Array(4); u.set({ [Symbol.iterator]() { throw 1; }, length: 2, 0: 5, 1: 6 }); return u; });
t('set str', () => { const u = new Uint8Array(4); u.set('123'); return u; });
t('set num', () => { const u = new Uint8Array(4); u.set(5); return u; });
t('set null', () => { const u = new Uint8Array(4); u.set(null); return u; });
t('set far', () => { const u = new Uint8Array(4); u.set([1, 2], 3); return u; });
class X extends Uint8Array { constructor(...a) { super(...a); this.n = a.length; } }
t('X.from', () => { const x = X.from([1, 2, 3]); return [x instanceof X, x.n, x.length, x.join('-')]; });
t('X.of', () => { const x = X.of(4, 5); return [x instanceof X, x.n, x.length, x.join('-')]; });
t('X.from map', () => { const log = []; const x = X.from([1, 2, 3], function (v, i) { log.push(v, i, this.q); return v * 2; }, { q: 'q' }); return [x instanceof X, x.join('-'), log.join()]; });
t('order', () => { const log = []; class Y extends Uint8Array { constructor(n) { super(n); log.push('new ' + n); } } Y.from({ *[Symbol.iterator]() { log.push('a'); yield 1; log.push('b'); yield 2; log.push('c'); } }, v => { log.push('map ' + v); return { valueOf() { log.push('conv ' + v); return v; } }; }); return log; });
t('order of', () => { const log = []; class Y extends Uint8Array { constructor(n) { super(n); log.push('new ' + n); } } Y.of({ valueOf() { log.push('v1'); return 1; } }, { valueOf() { log.push('v2'); return 2; } }); return log; });
t('small', () => Uint8Array.from.call(function () { return new Uint8Array(1); }, [1, 2]));
t('big', () => Uint8Array.from.call(function () { return new Uint8Array(4); }, [1, 2]));
t('other', () => Uint8Array.of.call(Float64Array, 1.5, 2.5));
t('fn', () => Uint8Array.of.call(function () { return {}; }, 1));
t('str', () => Uint8Array.from('123'));
t('num', () => Uint8Array.from(5)); t('bool', () => Uint8Array.from(true)); t('alike', () => Uint8Array.from({ length: 2, 0: 9, 1: 8 }));
t('map it', () => Uint8Array.from(new Map([[1, 2]]).values())); t('gen', () => Uint8Array.from((function* () { yield 1; yield 2; })()));
t('big64', () => BigInt64Array.from([1n, 2n])); t('big64 num', () => BigInt64Array.from([1])); t('big64 of', () => BigInt64Array.of(1));
t('own', () => [Uint8Array.hasOwnProperty('from'), Object.getPrototypeOf(Uint8Array).hasOwnProperty('from'), Reflect.ownKeys(Object.getPrototypeOf(Uint8Array)).map(String).join(' '), Reflect.ownKeys(Uint8Array).map(String).join(' '), Uint8Array.from === Int8Array.from, Uint8Array.from.length, Uint8Array.of.length]);
t('ta props', () => { const T = Object.getPrototypeOf(Uint8Array); return [T.name, T.length, typeof T.prototype, T[Symbol.species] === T, Uint8Array[Symbol.species] === Uint8Array]; });
t('mapper this', () => { let th; Uint8Array.from([1], function () { th = this === globalThis; return 1; }); return th; });
t('from ta', () => Uint8Array.from(new Float32Array([1.5, 300]))); t('from ta f', () => Float32Array.from(new Uint8Array([1, 2]), x => x / 2));
