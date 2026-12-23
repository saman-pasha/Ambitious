// the frames a stack leaves out: the errors' own constructors, captureStackTrace's function; Symbol.toStringTag
const raw = (s, n = 1) => String(s).split('\n').slice(1, 1 + n).map((x) => x.trim().replace(/(file:\/\/)?\/[^ ():]*\/([^\/ ()]*)/g, '$2')).join(' | ');
const st = () => new Error('m').stack.split('\n').slice(2).join('\n');
const tp = () => { const l = new Error('m').stack.split('\n'); return l[2].trim().replace(/(file:\/\/)?\/[^ ():]*\/([^\/ ()]*)/g, '$2').replace(/:\d+:\d+/, ''); };
const t = (l, f) => { try { console.log(l + ': ' + f()); } catch (e) { console.log(l + ': threw ' + e.message); } };
{ const o = {}; Object.defineProperty(o, 'k', { value: function f() { return tp(); } }); t('nonenum other name', () => o.k()); }
{ const o = {}; Object.defineProperty(o, 'k', { value: (() => function () { return tp(); })() }); t('nonenum nameless', () => o.k()); }
{ const o = {}; Object.defineProperty(o, 'k', { value: function f() { return tp(); }, enumerable: true }); t('enum other name', () => o.k()); }
{ const o = {}; Object.defineProperty(o, 'k', { get: function f() { return tp(); } }); t('nonenum getter', () => o.k); }
{ const o = {}; Object.defineProperty(o, 'k', { get: function f() { return tp(); }, enumerable: true }); t('enum getter', () => o.k); }
{ class A { m() { return tp(); } } A.prototype.z = A.prototype.m; t('class method two', () => new A().z()); }
{ class A { m() { return tp(); } } const m = A.prototype.m; delete A.prototype.m; A.prototype.z = m; t('class method moved', () => new A().z()); }
{ const f = function f() { return tp(); }; const o = { a: f, b: f }; t('two keys', () => o.a()); }
{ const f = function f() { return tp(); }; const o = { a: f, b: f, c: f }; t('three keys', () => o.a()); }
{ const f = function f() { return tp(); }; const o = Object.create({ a: f }); o.a = f; t('same key twice in chain', () => o.a()); }
{ const f = function f() { return tp(); }; const o = Object.create({ a: f }); o.b = f; t('two keys in chain', () => o.a()); }
{ const f = function f() { return tp(); }; const o = { [Symbol('s')]: f }; t('symbol only', () => o[Object.getOwnPropertySymbols(o)[0]]()); }
{ const f = function f() { return tp(); }; const o = { 5: f }; t('index only', () => o[5]()); }
{ const f = function f() { return tp(); }; const o = [f]; t('array element', () => o[0]()); }
{ const f = function f() { return tp(); }; const o = new Proxy({ a: f }, {}); t('proxy', () => o.a()); }
{ const f = function f() { return tp(); }; const o = Object.create(new Proxy({ a: f }, {})); t('proxy proto', () => o.a()); }
{ const f = function f() { return tp(); }; globalThis.gg = f; t('global', () => gg()); t('globalThis.', () => globalThis.gg()); }
{ const f = function f() { return tp(); }; String.prototype.zz = f; t('primitive', () => 'x'.zz()); t('number.call', () => f.call(5)); t('bool', () => f.call(true)); t('sym', () => f.call(Symbol())); t('big', () => f.call(5n)); }
{ const f = function f() { return tp(); }; class F2 { } t('in class instance', () => { const x = new F2(); x.q = f; return x.q(); }); }
{ const f = function f() { return tp(); }; t('null proto', () => { const x = Object.create(null); x.q = f; return x.q(); }); }
{ const f = function f() { return tp(); }; t('date', () => { const x = new Date(); x.q = f; return x.q(); }); t('map', () => { const x = new Map(); x.q = f; return x.q(); }); t('ext map', () => { const x = new (class MM extends Map { })(); x.q = f; return x.q(); }); t('arr', () => { const x = []; x.q = f; return x.q(); }); t('err', () => { const x = new TypeError(); x.q = f; return x.q(); }); t('fn', () => { const x = function named() { }; x.q = f; return x.q(); }); t('arrow fn', () => { const x = () => { }; x.q = f; return x.q(); }); t('bound', () => { const x = (function qq() { }).bind(); x.q = f; return x.q(); }); t('args', () => { const x = (function () { return arguments; })(); x.q = f; return x.q(); }); t('class', () => { const x = class KK { }; x.q = f; return x.q(); }); t('regexp', () => { const x = /a/; x.q = f; return x.q(); }); t('promise', () => { const x = Promise.resolve(); x.q = f; return x.q(); }); t('math', () => { Math.q = f; return Math.q(); }); t('u8', () => { const x = new Uint8Array(1); x.q = f; return x.q(); }); t('ab', () => { const x = new ArrayBuffer(1); x.q = f; return x.q(); }); t('weakref', () => { const x = new WeakRef({}); x.q = f; return x.q(); }); t('intl', () => { const x = new Intl.NumberFormat(); x.q = f; return x.q(); }); t('gen', () => { const x = (function* gn() { })(); x.q = f; return x.q(); }); t('reflect', () => { Reflect.q = f; return Reflect.q(); }); t('new Number', () => { const x = new Number(5); x.q = f; return x.q(); }); t('global Object', () => { Object.q = f; return Object.q(); }); }
// skipping
const all = (e) => String(e.stack).split('\n').slice(1, 4).map((x) => x.trim().replace(/(file:\/\/)?\/[^ ():]*\/([^\/ ()]*)/g, '$2')).filter((x) => /p15/.test(x)).map((x) => x.replace(/:\d+:\d+/, '')).join(' | ');
function F() { } 
t('Reflect.construct(Error,[],F)', () => all((function a() { return Reflect.construct(Error, [], F); })()));
t('Reflect.construct(Error,[],Error)', () => all((function a() { return Reflect.construct(Error, []); })()));
t('Reflect.construct(Error,[],bound)', () => all((function a() { return Reflect.construct(Error, [], F.bind()); })()));
t('Reflect.construct(Error,[],proxy)', () => all((function a() { return Reflect.construct(Error, [], new Proxy(F, {})); })()));
class E1 extends Error { } class E2 extends E1 { constructor(m) { super(m); } } class E3 extends E2 { constructor(m) { super(m); this.z = 1; } }
t('E1', () => all((function a() { return new E1('m'); })())); t('E2', () => all((function a() { return new E2('m'); })())); t('E3', () => all((function a() { return new E3('m'); })()));
t('E3 in E3', () => all((function a() { class R extends Error { constructor(n) { super(n); if (n) this.inner = new R(n - 1); } } return new R(1).inner; })()));
t('old style', () => all((function a() { function Old() { const e = Error.call(this, 'x'); this.e = e; } return new Old().e; })()));
t('old apply', () => all((function a() { function Old() { const e = Error.apply(this, ['x']); this.e = e; } return new Old().e; })()));
t('Error in map', () => all([1].map(Error)[0]));
t('new Proxy(Error)', () => all((function a() { return new (new Proxy(Error, {}))('m'); })()));
t('bound Error', () => all((function a() { return new (Error.bind(null, 'm'))(); })()));
t('bound Error call', () => all((function a() { return Error.bind(null, 'm')(); })()));
t('Error.call', () => all((function a() { return Error.call(null, 'm'); })()));
t('AggregateError', () => all((function a() { return new AggregateError([], 'm'); })()));
t('AggregateError()', () => all((function a() { return AggregateError([], 'm'); })()));
{ try { Error.captureStackTrace(new Proxy({}, {})); console.log('proxy ok'); } catch (e) { console.log('cst proxy: ' + e.message); } }
{ try { const f = () => { }; Error.captureStackTrace(f); console.log('cst fn: ' + typeof f.stack); } catch (e) { console.log('cst fn: ' + e.message); } }
{ try { const f = (function () { }).bind(); Error.captureStackTrace(f); console.log('cst bound: ' + typeof f.stack); } catch (e) { console.log('cst bound: ' + e.message); } }
{ const e = new Error('q'); Object.defineProperty(e, 'stack', { get() { return 'own'; }, configurable: true }); console.log('redefined: ' + e.stack + ' ' + (new Error('z').stack.length > 10)); }
{ const e = new Error('q'); Object.defineProperty(e, 'stack', { enumerable: true }); console.log('made enumerable: ' + Object.keys(e) + ' ' + Object.keys(new Error('z'))); }
{ const e = new Error('q'); Object.defineProperty(e, 'stack', { value: 5 }); console.log('made data: ' + JSON.stringify(Object.getOwnPropertyDescriptor(e, 'stack'))); }
{ const e = new Error('q'); Object.defineProperty(e, 'stack', { value: 5, writable: false, configurable: false }); try { Error.captureStackTrace(e); console.log('cst over fixed ok'); } catch (x) { console.log('cst over fixed: ' + x.message); } }
{ const e = {}; Object.defineProperty(e, 'stack', { get() { return 'g'; }, configurable: true, enumerable: true }); Error.captureStackTrace(e); console.log('cst over accessor: ' + typeof e.stack + ' ' + Object.keys(e)); }
{ const e = { stack: 1 }; Error.captureStackTrace(e); console.log('cst over enumerable: ' + Object.keys(e) + ' ' + JSON.stringify(Object.getOwnPropertyDescriptor(e, 'stack').enumerable)); }
{ const e = new Error('q'); const c = { ...e }; console.log('spread: ' + Object.keys(c)); const a = Object.assign({}, e); console.log('assign: ' + Object.keys(a)); console.log('json: ' + JSON.stringify(e)); }
{ let s = ''; for (const k in new Error('q')) s += k; console.log('for in: ' + s); }
