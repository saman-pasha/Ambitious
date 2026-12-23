// Error.stackTraceLimit, captureStackTrace, prepareStackTrace and its call sites
// (node wraps a classic file in a function of its own: its frame made V8's)
{ const log = console.log; console.log = (...a) => log(...a.map((x) => typeof x === 'string' ? x.replace(/Object\.<anonymous> \((\S+\.js:\d+:\d+)\)/g, '$1') : x)); }
const raw = (s) => String(s).split('\n').filter((x) => !/node:internal|node:async/.test(x)).map((x) => x.replace(/(file:\/\/)?\/[^ ():]*\/([^\/ ()]*)/g, '$2').trim()).join(' | ');
const show = (l, v) => console.log(l + ': ' + raw(v));
const desc = (e) => { const d = Object.getOwnPropertyDescriptor(e, 'stack'); return d ? Object.keys(d).join() + ' ' + d.enumerable + d.configurable + d.writable : 'none'; };
// stackTraceLimit
{
  const lim = Error.stackTraceLimit; show('limit default', lim);
  const at = (v) => { Error.stackTraceLimit = v; const e = (function a() { return (function b() { return (function c() { return new Error('m'); })(); })(); })(); Error.stackTraceLimit = lim; const n = typeof e.stack === 'string' ? e.stack.split('\n').filter((l) => !/node:/.test(l)).length - 1 : 'no'; show('limit ' + String(v === Infinity ? 'Inf' : typeof v + ' ' + String(v)), n + ' ' + typeof e.stack + ' ' + Reflect.ownKeys(e).join() + ' ' + desc(e)); };
  for (const v of [0, 1, 2, 2.9, -1, -0, NaN, Infinity, -Infinity, 1e10, '2', null, undefined, true, {}, { valueOf() { return 2; } }, 2n]) at(v);
  delete Error.stackTraceLimit; { const e = new Error('m'); show('limit deleted', typeof e.stack + ' ' + Reflect.ownKeys(e).join()); } Error.stackTraceLimit = lim;
  let n = 0; Object.defineProperty(Error, 'stackTraceLimit', { get() { n++; return 1; }, configurable: true }); { const e = new Error('m'); show('limit getter', typeof e.stack + ' ' + Reflect.ownKeys(e).join() + ' ' + n); } delete Error.stackTraceLimit;
  Object.getPrototypeOf(Error).stackTraceLimit = 1; { const e = new Error('m'); show('limit inherited', typeof e.stack + ' ' + Reflect.ownKeys(e).join()); } delete Object.getPrototypeOf(Error).stackTraceLimit;
  Error.stackTraceLimit = 'x'; { const o = {}; Error.captureStackTrace(o); show('cst limit string', typeof o.stack + ' ' + Reflect.ownKeys(o).join() + ' ' + desc(o)); } 
  Error.stackTraceLimit = 0; { const o = {}; Error.captureStackTrace(o); show('cst limit 0', o.stack + ' ' + Reflect.ownKeys(o).join() + ' ' + desc(o)); show('new limit 0', new Error('zero').stack); } 
  Error.stackTraceLimit = lim;
  TypeError.stackTraceLimit = 1; show('on TypeError', (function a() { return new TypeError('m'); })().stack.split('\n').length > 2); delete TypeError.stackTraceLimit;
}
// captureStackTrace(o, fn)
{
  function a() { return b(); } function b() { return c(); } function c() { const o = {}; Error.captureStackTrace(o, a.skip); return o.stack; }
  for (const f of [undefined, null, a, b, c, function other() { }, 5, 'x', {}, Error, class Q { }]) { a.skip = f; show('cst skip ' + (typeof f === 'function' ? f.name : String(f)), a()); }
  show('cst rec', (function r(n) { if (n) return r(n - 1); const o = {}; Error.captureStackTrace(o, r); return o.stack; })(3));
  show('cst returns', String(Error.captureStackTrace({})));
  a.skip = Array.prototype.map; show('cst skip native', [1].map(function q() { return c(); })[0]);
  function N() { Error.captureStackTrace(this, N); } show('cst new N', new N().stack); class M extends N { } show('cst new M', new M().stack); show('cst new M name', (() => { M.prototype.name = 'MM'; return new M().stack; })());
}
// prepareStackTrace
{
  const old = Error.prepareStackTrace;
  let calls = [];
  Error.prepareStackTrace = function (e, s) { calls.push([this === Error, arguments.length, e instanceof Error, Array.isArray(s), s.length > 0, s[0] && Object.prototype.toString.call(s[0]), s[0] && s[0].constructor && s[0].constructor.name].join()); return 'P:' + s.map((x) => x.getFunctionName()).slice(0, 1).join('/'); };
  const e = (function a() { return new Error('m'); })(); show('calls at construction', calls.length); show('prepared', e.stack); show('calls', calls.length + ' ' + calls[0]); e.stack; show('calls again', calls.length);
  { const o = {}; Error.captureStackTrace(o); show('cst calls before read', calls.length); show('cst prepared', o.stack); show('  ', calls.length + ' ' + calls[1]); }
  Error.prepareStackTrace = () => 5; { const e = new Error('m'); show('prepare returns 5', typeof e.stack + ' ' + e.stack + ' ' + desc(e)); }
  Error.prepareStackTrace = () => undefined; { const e = new Error('m'); show('prepare returns undefined', typeof e.stack + ' ' + desc(e)); }
  Error.prepareStackTrace = (e, s) => s; { const e = new Error('m'); show('prepare returns sites', Array.isArray(e.stack) + ' ' + (e.stack === e.stack)); }
  Error.prepareStackTrace = () => { throw new TypeError('in prepare'); }; { try { const e = new Error('m'); show('constructed', 'ok'); show('prepare throws', e.stack); } catch (x) { Error.prepareStackTrace = undefined; show('prepare threw', x.message); } }
  Error.prepareStackTrace = 5; { const e = new Error('m'); show('prepare 5', e.stack); }
  Error.prepareStackTrace = null; { const e = new Error('m'); show('prepare null', e.stack); }
  { Error.prepareStackTrace = () => 'before'; const e = new Error('m'); Error.prepareStackTrace = () => 'after'; show('set between', e.stack); Error.prepareStackTrace = undefined; const e2 = new Error('m'); Error.prepareStackTrace = () => 'after'; show('set after', e2.stack); }
  { let n = 0; Error.prepareStackTrace = (e, s) => { n++; return new Error('inner ' + n).stack; }; const e = new Error('m'); show('prepare nested', e.stack); show('  n', n); }
  { Error.prepareStackTrace = undefined; const e = new Error('m'); let n = 0; Object.defineProperty(Error, 'prepareStackTrace', { get() { n++; return () => 'got'; }, configurable: true }); show('prepare getter', e.stack + ' ' + n); delete Error.prepareStackTrace; }
  { try { null.x; } catch (e) { Error.prepareStackTrace = (e, s) => e.message + ' ' + s.filter((x) => !/^node:/.test(x.getFileName())).length; show('engine error', e.stack); } }
  { TypeError.prepareStackTrace = () => 'TE'; Error.prepareStackTrace = undefined; show('TypeError.prepare', new TypeError('m').stack); delete TypeError.prepareStackTrace; }
  if (old === undefined) delete Error.prepareStackTrace; else Error.prepareStackTrace = old;
}
// CallSite
{
  const old = Error.prepareStackTrace;
  Error.prepareStackTrace = (e, s) => s;
  const s0 = (function named() { return new Error('m').stack; })()[0]; const P = Object.getPrototypeOf(s0);
  show('proto keys', Object.getOwnPropertyNames(P).join()); show('own keys', Reflect.ownKeys(s0).map(String).join()); show('attrs', JSON.stringify(Object.getOwnPropertyDescriptor(P, 'getThis'))); show('len', P.getThis.length + P.getThis.name); show('tag', Object.prototype.toString.call(s0)); show('ctor', String(P.constructor).split('\n')[0]); show('proto of proto', Object.getPrototypeOf(P) === Object.prototype); show('extensible', Object.isExtensible(s0) + ' ' + Object.isFrozen(s0));
  try { P.getThis.call({}); } catch (x) { Error.prepareStackTrace = undefined; show('bad receiver', x.name + ': ' + x.message); Error.prepareStackTrace = (e, s) => s; }
  try { P.toString.call({}); } catch (x) { Error.prepareStackTrace = undefined; show('bad receiver toString', x.name + ': ' + x.message); Error.prepareStackTrace = (e, s) => s; }
  const names = ['getThis', 'getTypeName', 'getFunction', 'getFunctionName', 'getMethodName', 'getFileName', 'getLineNumber', 'getColumnNumber', 'getEvalOrigin', 'isToplevel', 'isEval', 'isNative', 'isConstructor', 'isAsync', 'isPromiseAll', 'getPromiseIndex', 'getScriptNameOrSourceURL', 'getScriptHash', 'getEnclosingLineNumber', 'getEnclosingColumnNumber', 'getPosition', 'toString'];
  const v = (x) => x === globalThis ? 'GLOBAL' : typeof x === 'function' ? 'fn ' + x.name : x === null ? 'null' : typeof x === 'object' ? 'obj ' + Object.prototype.toString.call(x) : typeof x === 'string' ? raw(x).replace(/^.*\//, '') : String(x);
  const dump = (l, s, skip) => show(l, names.filter((n) => !skip || !skip.test(n)).map((n) => { try { return n + '=' + (typeof s[n] === 'function' ? v(s[n]()) : 'absent'); } catch (x) { return n + ' threw'; } }).join(' '));
  const plain = function () { return new Error('m').stack; }; dump('plain', plain()[0]); dump('strict', (function () { 'use strict'; return new Error('m').stack; })()[0]);
  const o = { m() { return new Error('m').stack; }, get g() { return new Error('m').stack; } }; dump('method', o.m()[0]); dump('getter', o.g[0]);
  class C { constructor() { this.s = new Error('m').stack; } static st() { return new Error('m').stack; } } dump('ctor', new C().s[0]); dump('static', C.st()[0]);
  dump('native', [1].map(() => new Error('m').stack)[0][1]);
  dump('eval', eval('new Error("m").stack')[0]); dump('eval sourceURL', eval('new Error("m").stack\n//# sourceURL=zz.js')[0]); dump('Function', new Function('return new Error("m").stack')()[0]);
  dump('number this', (function f() { return new Error('m').stack; }).call(5)[0]); dump('strict number this', (function f() { 'use strict'; return new Error('m').stack; }).call(5)[0]);
  (async () => { const inner = async () => { await null; return new Error('m').stack; }; const outer = async () => (await inner()); const st = await outer(); const mine = (s) => s.filter((x) => !/^node:/.test(x.getFileName())); dump('async', mine(st)[1], /This|Function$|TypeName/); const all = await Promise.all([1, (async () => { await null; return new Error('m').stack; })()]); dump('async all', mine(all[1])[1], /This|Function$|TypeName/); Error.prepareStackTrace = old; })();
}
