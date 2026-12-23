// where a name is found: a key deleted and still in the shape, a with's object before a function's own variables,
// Object.create's descriptors, the array's functions' lengths, the global's constants
function read(o) { return typeof o.toString; }
var o1 = { toString: 1, b: 2 }; delete o1.toString;
console.log(read(o1), read(o1), read(o1));
var o2 = { toString: 5, b: 3 }; console.log(read(o2), read(o1), read({ b: 1 }));
function P() {} P.prototype.x = 'proto';
function readX(o) { return o.x; }
var a = new P(); a.x = 'own'; a.y = 1; delete a.x;
console.log(readX(a), readX(a)); a.x = 'again'; console.log(readX(a), readX(new P()));
var b = new P(); b.x = 1; b.y = 2; console.log(readX(b), readX(a));
Object.setPrototypeOf(a, { x: 'other' }); delete a.x; console.log(readX(a), readX(b));

function f1(a) { var title = 'outer'; with (a) { return title; } }
function f2(a, title) { with (a) { return title; } }
function f3(a) { var p = 'p', q = 'q'; with (a) { return p + q; } }
function f4(a) { var p = 1, q = 2; with (a) { if (p < q) return 'less'; return 'more'; } }
function f5(a) { var p = 1; with (a) { p = p + 1; } return p; }
function f6(a) { var n = 0, i = 0; with (a) { while (i < 3) { n += i; i++; } } return [n, i, a.i]; }
console.log(f1({ title: 'with' }), f1({}), f2({ title: 'with' }, 'arg'), f2({}, 'arg'));
console.log(f3({ p: 'P' }), f3({ q: 'Q' }), f3({ p: 'P', q: 'Q' }), f3({}));
console.log(f4({ p: 5 }), f4({ q: 0 }), f4({})); var w = { p: 10 }; console.log(f5(w), w.p, f5({}));
console.log(f6({}).join(), f6({ i: 1 }).join());
function f7(a) { var i = 0, k = 9; with (a) { i++; i += 1; i = i + 1; --i; i--; for (; k < 12; k++); } return [i, k]; }
function f8(a) { var i = 0, s = 'a'; with (a) { var r = i++ + ++i; s += 'b'; s = s + 'c'; } return [i, r, s]; }
console.log(f7({}).join(), f7({ i: 1 }).join(), f7({ k: 1 }).join(), f8({}).join(), f8({ i: 1, s: 1 }).join());

var log = [], made = Object.create({ base: 1 }, {
  got: { get: function () { return 'got ' + this.base; }, enumerable: true }, set: { set: function (v) { log.push(v); }, configurable: true },
  value: { value: 3 }, wide: { value: 4, writable: true, enumerable: true, configurable: true }, [Symbol.for('s')]: { value: 'sym' }
});
made.set = 'v'; made.value = 9; made.wide = 5;
console.log(made.got, log.join(), made.value, made.wide, made[Symbol.for('s')], Object.keys(made).join());
console.log(JSON.stringify(Object.getOwnPropertyDescriptors(made)), typeof Object.getOwnPropertyDescriptor(made, 'got').get);
[[{}, null], [{}, { a: 5 }], [{}, { a: { get: 1 } }], [{}, { a: { value: 1, get: function () {} } }], [5, {}]].forEach(function (x) { try { console.log(String(Object.create(x[0], x[1]))); } catch (e) { console.log(e.name + ': ' + e.message); } });
console.log(Object.keys(Object.create({}, undefined)).length, Object.getPrototypeOf(Object.create(null, {})));

console.log(Object.getOwnPropertyNames(Array.prototype).filter(function (k) { return typeof Array.prototype[k] === 'function'; }).sort().map(function (k) { return k + Array.prototype[k].length; }).join());
['undefined', 'NaN', 'Infinity'].forEach(function (k) { var d = Object.getOwnPropertyDescriptor(globalThis, k); console.log(k, d.writable, d.enumerable, d.configurable, delete globalThis[k], (function () { 'use strict'; try { globalThis[k] = 1; } catch (e) { return e.name; } })()); });
console.log(['encoding', 'encode', 'encodeInto'].map(function (k) { return Object.getOwnPropertyDescriptor(TextEncoder.prototype, k).enumerable; }).join(), ['encoding', 'fatal', 'ignoreBOM', 'decode'].map(function (k) { return Object.getOwnPropertyDescriptor(TextDecoder.prototype, k).enumerable; }).join());
