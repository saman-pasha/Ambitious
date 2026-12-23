var roots = 'Object Function Array String Number Boolean Symbol BigInt Math JSON Reflect Proxy Promise Map Set WeakMap WeakSet WeakRef FinalizationRegistry Date RegExp Error AggregateError EvalError RangeError ReferenceError SyntaxError TypeError URIError SuppressedError ArrayBuffer SharedArrayBuffer DataView Atomics Int8Array Uint8Array Uint8ClampedArray Int16Array Uint16Array Int32Array Uint32Array Float16Array Float32Array Float64Array BigInt64Array BigUint64Array Iterator AsyncIterator DisposableStack AsyncDisposableStack Intl Temporal WebAssembly globalThis eval isFinite isNaN parseFloat parseInt decodeURI decodeURIComponent encodeURI encodeURIComponent escape unescape NaN Infinity undefined'.split(' ');
var seen = new Map(), out = [];
function nm(k) { return typeof k == 'symbol' ? '[' + k.description + ']' : k; }
function walk(o, path, depth) {
  if (seen.has(o) || depth > 6) return; seen.set(o, path);
  var ks = Reflect.ownKeys(o);
  for (var k of ks) {
    if (path == 'globalThis') break;
    var d = Object.getOwnPropertyDescriptor(o, k), p = path + '.' + nm(k), f = (d.writable ? 'w' : '') + (d.enumerable ? 'e' : '') + (d.configurable ? 'c' : '');
    for (var part of ['value', 'get', 'set']) {
      if (!(part in d) || d[part] === undefined && part != 'value') continue;
      var v = d[part], t = v === null ? 'null' : typeof v;
      out.push((part == 'value' ? '' : part + ' ') + p + ' ' + t + ' ' + f + (t == 'function' ? ' ' + v.length + ' ' + JSON.stringify(v.name) : t == 'object' ? ' ' + Object.prototype.toString.call(v) : ' ' + String(v).slice(0, 40)));
      if (t == 'function' || t == 'object' && v) walk(v, p, depth + 1);
    }
  }
  var pr = Object.getPrototypeOf(o); if (pr && !seen.has(pr)) { out.push('proto ' + path); walk(pr, path + '.__proto__', depth + 1); }
}
for (var r of roots) { var v; try { v = globalThis[r]; } catch (e) { } out.push('global ' + r + ' ' + (r in globalThis ? typeof v : 'MISSING')); if (v && (typeof v == 'object' || typeof v == 'function')) walk(v, r, 0); }
walk(Object.getPrototypeOf(function* () { }), 'GeneratorFunction.prototype', 0); walk(Object.getPrototypeOf(async function () { }), 'AsyncFunction.prototype', 0); walk(Object.getPrototypeOf(async function* () { }), 'AsyncGeneratorFunction.prototype', 0);
walk(Object.getPrototypeOf([][Symbol.iterator]()), 'ArrayIterator.prototype', 0); walk(Object.getPrototypeOf(new Map().entries()), 'MapIterator.prototype', 0); walk(Object.getPrototypeOf(new Set().values()), 'SetIterator.prototype', 0); walk(Object.getPrototypeOf(''[Symbol.iterator]()), 'StringIterator.prototype', 0); walk(Object.getPrototypeOf('a'.matchAll(/a/g)), 'RegExpStringIterator.prototype', 0);
for (var i = 0; i < out.length; i += 40) console.log(out.slice(i, i + 40).join('\n'));
