// the words and the frames of the engine's own functions that refuse what they are given
const out = [];
function t(n, f) { let r; try { f(); r = 'no throw'; } catch (e) { const s = String(e && e.stack).split('\n'); r = s[0] + ' | ' + (s[1] || '').trim().replace(/\/\S*\//, ''); const p = Error.prepareStackTrace; } console.log(n + ' => ' + r); }
function g(n, f) { const p = Error.prepareStackTrace; Error.prepareStackTrace = (e, s) => s[0]; let r; try { f(); r = 'no throw'; } catch (e) { const s = e.stack; r = s && s.getFunctionName ? [s.getFunctionName(), s.getTypeName(), s.getMethodName(), s.isNative(), s.isToplevel()].join(' ; ') : String(s); } Error.prepareStackTrace = p; console.log(n + ' == ' + r); }
const SP = String.prototype;
for (const k of Object.getOwnPropertyNames(SP).sort()) {
  if (typeof SP[k] !== 'function' || k === 'constructor') continue;
  t(k, () => SP[k].call(null)); g(k, () => SP[k].call(null));
}
const DV = DataView.prototype;
for (const k of Object.getOwnPropertyNames(DV)) {
  if (k === 'constructor') continue;
  const d = Object.getOwnPropertyDescriptor(DV, k);
  const f = d.value || d.get;
  t(k, () => f.call({})); g(k, () => f.call({}));
  t(k + ' far', () => f.call(new DataView(new ArrayBuffer(1)), 5, 1)); g(k + ' far', () => f.call(new DataView(new ArrayBuffer(1)), 5, 1));
}
t('fcp a', () => String.fromCodePoint('a'));
t('fcp 1.5', () => String.fromCodePoint(1.5));
t('fcp obj', () => String.fromCodePoint({}));
t('fcp big', () => String.fromCodePoint(1e10));
t('fcp -0', () => String.fromCodePoint(-0));
t('fcp inf', () => String.fromCodePoint(65, Infinity));
t('wm str', () => new WeakMap(['ab']));
t('wm sym', () => new WeakMap([Symbol('x')]));
t('wm null', () => new WeakMap([null]));
t('map null', () => new Map([null]));
const TA = Object.getPrototypeOf(Uint8Array);
t('new TA', () => new TA()); t('TA()', () => TA()); t('new TA(1)', () => new TA(1));
t('Reflect TA', () => Reflect.construct(TA, []));
t('class ext TA', () => new (class X extends TA { })());
t('TA.from', () => TA.from([1])); t('TA.of', () => TA.of(1));
const u = new Uint8Array(2);
for (const k of ['map', 'filter', 'forEach', 'some', 'every', 'find', 'findIndex', 'findLast', 'findLastIndex', 'reduce', 'reduceRight', 'sort', 'toSorted']) { t('ta.' + k, () => u[k](5)); t('ta.' + k + ' obj', () => u[k]({})); t('ta.' + k + ' none', () => u[k]()); }
t('from f', () => Uint8Array.from([1], 5)); t('from f2', () => Uint8Array.from([1], {}));
t('from undef', () => Uint8Array.from()); t('from null f', () => Uint8Array.from(null, 5));
t('from it5', () => Uint8Array.from({ [Symbol.iterator]: 5 })); t('from it null', () => Uint8Array.from({ [Symbol.iterator]: null, length: 1 }));
t('of recv', () => Uint8Array.of.call({})); t('of undef', () => Uint8Array.of.call(undefined)); t('of num', () => Uint8Array.of.call(5)); t('from recv', () => Uint8Array.from.call({}, [])); t('of arrow', () => Uint8Array.of.call(() => 1)); t('of Array', () => Uint8Array.of.call(Array, 1)); t('from Array', () => Uint8Array.from.call(Array, [1]));
t('big radix', () => (1n).toString(99)); t('big radix 1', () => (1n).toString(1)); t('big radix x', () => (1n).toString('x')); t('big radix sym', () => (1n).toString(Symbol()));
t('num radix', () => (1).toString(99));
for (const k of ['toLocaleUpperCase', 'toLocaleLowerCase', 'localeCompare', 'normalize']) for (const a of ['x', 5, null, {}, ['x'], 'en-US-', '']) t(k + ' ' + JSON.stringify(a), () => 'a'[k](a, a));
t('freeze ta', () => Object.freeze(new Uint8Array(4))); t('freeze ta0', () => Object.freeze(new Uint8Array(0))); t('seal ta', () => Object.seal(new Uint8Array(4))); t('pe ta', () => Object.preventExtensions(new Uint8Array(4)));
t('freeze ta track', () => Object.freeze(new Uint8Array(new ArrayBuffer(0, { maxByteLength: 8 })))); t('seal ta track', () => Object.seal(new Uint8Array(new ArrayBuffer(0, { maxByteLength: 8 })))); t('freeze dv', () => Object.freeze(new DataView(new ArrayBuffer(4))));
console.log(Object.isFrozen(new Uint8Array(0)), Object.isFrozen(Object.preventExtensions(new Uint8Array(0))), Object.isFrozen(Object.preventExtensions(new Uint8Array(1))), Object.isSealed(Object.preventExtensions(new Uint8Array(1))), Object.isSealed(Object.preventExtensions(new Uint8Array(0))));
t('ipo null', () => Object.prototype.isPrototypeOf.call(null, {})); t('ipo null prim', () => console.log(Object.prototype.isPrototypeOf.call(null, 5))); t('ipo prim', () => console.log(Object.prototype.isPrototypeOf.call(5, {})));
for (const a of [5, 'ab', true, 5n, Symbol()]) { t('apply ' + typeof a, () => (function () { }).apply(null, a)); t('Reflect.apply ' + typeof a, () => Reflect.apply(function () { }, null, a)); t('Reflect.construct ' + typeof a, () => Reflect.construct(function () { }, a)); }
t('Reflect.apply none', () => Reflect.apply(function () { }, null)); t('Reflect.construct none', () => Reflect.construct(function () { }));
t('apply fn', () => (function () { console.log(arguments.length); }).apply(null, function (a, b) { }));
const hi = Function.prototype[Symbol.hasInstance];
console.log(typeof hi, hi.name, hi.length, JSON.stringify(Object.getOwnPropertyDescriptor(Function.prototype, Symbol.hasInstance)), Reflect.ownKeys(Function.prototype).map(String).join());
t('hi arrow', () => hi.call(() => { }, {})); t('hi none', () => console.log(hi.call({}, {}), hi.call(null, {}), hi.call(Object, {}), hi.call(Object, 5), hi.call(Object.bind(null), [])));
t('inst arrow', () => ({}) instanceof (() => { })); t('inst arrow prim', () => console.log(5 instanceof (() => { }))); t('inst bound', () => ({}) instanceof (() => { }).bind()); t('inst obj', () => ({}) instanceof ({})); t('inst own', () => ({}) instanceof ({ [Symbol.hasInstance]: 5 })); t('inst own2', () => console.log(({}) instanceof ({ [Symbol.hasInstance]: () => 5 })));
g('inst arrow', () => ({}) instanceof (() => { })); g('hi arrow', () => hi.call(() => { }, {}));
class E1 { static [Symbol.hasInstance](x) { return x === 1; } } console.log(1 instanceof E1, 2 instanceof E1);
t('hi assign', () => { 'use strict'; const f = function () { }; f[Symbol.hasInstance] = () => 1; }); t('hi def', () => { const f = function () { }; Object.defineProperty(f, Symbol.hasInstance, { value: () => true }); console.log(5 instanceof f); });
t('gb null', () => Object.groupBy(null, 5)); t('gb undef', () => Object.groupBy()); t('gb fn', () => Object.groupBy([], 5)); t('gb obj', () => Object.groupBy([], {})); t('gb it', () => Object.groupBy({}, x => x)); t('gb num', () => Object.groupBy(5, x => x)); t('mgb', () => Map.groupBy(undefined, x => x)); t('mgb fn', () => Map.groupBy([], 'x'));
t('from it5', () => Array.from({ [Symbol.iterator]: 5 })); t('from it null', () => console.log(Array.from({ [Symbol.iterator]: null, length: 1 }).length)); t('from it obj', () => Array.from({ [Symbol.iterator]: {} })); t('from it und', () => console.log(Array.from({ [Symbol.iterator]: undefined, length: 1 }).length));
t('from it get', () => { let n = 0; Array.from({ get [Symbol.iterator]() { n++; return function* () { }; } }); console.log('reads', n); });
t('from it ret', () => Array.from({ [Symbol.iterator]() { return 5; } })); t('from null', () => Array.from(null));
