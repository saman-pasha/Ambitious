// what Reflect.construct, new and extends take for a constructor, and Function.prototype called
const t = (name, f) => { let r; try { r = f(); r = typeof r === 'object' ? Object.prototype.toString.call(r) : String(r); } catch (e) { r = 'throws ' + (e instanceof Error ? e.constructor.name + ': ' + e.message : String(e)); } console.log(name + ': ' + r); };
const fns = { Fcall: Function.prototype.call, max: Math.max, arrow: () => 1, method: { m() { } }.m, getter: Object.getOwnPropertyDescriptor({ get x() { return 1; } }, 'x').get, async: async function a() { }, gen: function* g() { }, asyncgen: async function* ag() { }, asyncarrow: async () => 1, cls: class C { }, derived: class D extends Array { }, fn: function f() { }, bound: (function () { }).bind(), boundarrow: (() => 1).bind(), proxy: new Proxy(function () { }, {}), proxyarrow: new Proxy(() => 1, {}), Fproto: Function.prototype, num: 5, undef: undefined, nul: null, obj: {}, str: 'abc', sym: Symbol('q'), arr: [], Symbol, BigInt, Proxy, Math, parseInt, Date, Promise, evl: eval };
for (const k of Object.keys(fns)) {
  t('Reflect.construct target ' + k, () => { Reflect.construct(fns[k], []); return 'made'; });
  t('Reflect.construct newTarget ' + k, () => { Reflect.construct(function () { }, [], fns[k]); return 'made'; });
  t('new ' + k, () => { new fns[k](); return 'made'; });
  t('extends ' + k, () => { class X extends fns[k] { } return 'made'; });
}
t('Reflect.construct nothing', () => Reflect.construct());
t('Reflect.construct one', () => Reflect.construct(function () { }));
t('Reflect.construct no list', () => Reflect.construct(function () { }, 5));
t('Reflect.construct newTarget undefined given', () => Reflect.construct(function () { }, [], undefined));
t('Reflect.construct order', () => { const o = []; try { Reflect.construct(function () { }, { get length() { o.push('length'); return 0; } }, Math.max); } catch (e) { o.push(e.message); } return o.join(); });
t('Function.prototype()', () => Function.prototype());
t('Function.prototype(1, 2)', () => Function.prototype(1, 2));
t('Function.prototype.call(1)', () => Function.prototype.call(1));
t('new Function.prototype', () => new Function.prototype());
t('Function.prototype name length', () => JSON.stringify([Function.prototype.name, Function.prototype.length, typeof Function.prototype, String(Function.prototype)]));
t('own keys', () => Reflect.ownKeys(Function.prototype).map(String).join());
