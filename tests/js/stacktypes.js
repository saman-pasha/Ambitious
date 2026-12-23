// a stack's frames: the names of functions and of their receivers' types
// (node wraps a classic file in a function of its own: its frame made V8's)
{ const log = console.log; console.log = (...a) => log(...a.map((x) => typeof x === 'string' ? x.replace(/Object\.<anonymous> \((\S+\.js:\d+:\d+)\)/g, '$1') : x)); }
const cut = (s) => { const o = []; for (const x of String(s).split('\n').slice(1)) { if (/ MAIN /.test(x)) break; o.push(x.replace(/(file:\/\/)?\/[^ ():]*\/([^\/ ()]*)/g, '$2').trim()); } return o.join(' | '); }; (function MAIN() {
const show = (l, e) => console.log(l + ': ' + cut(e.stack));
const E = function () { return new Error('e'); };
// anonymous functions
show('iife', (function () { return new Error('e'); })());
show('iife arrow', (() => new Error('e'))());
show('iife named', (function nm() { return new Error('e'); })());
show('assigned later', (() => { let q; q = function () { return new Error('e'); }; return q(); })());
show('var fn', (() => { var q = function () { return new Error('e'); }; return q(); })());
show('var arrow', (() => { var q = () => new Error('e'); return q(); })());
show('prop fn', (() => { var q = {}; q.z = function () { return new Error('e'); }; return q.z(); })());
show('prop arrow', (() => { var q = {}; q.z = () => new Error('e'); return q.z(); })());
show('deep prop', (() => { var q = { a: {} }; q.a.z = function () { return new Error('e'); }; return q.a.z(); })());
show('proto prop', (() => { function P() {} P.prototype.z = function () { return new Error('e'); }; return new P().z(); })());
show('elem prop', (() => { var q = []; q[0] = function () { return new Error('e'); }; return q[0](); })());
show('elem prop s', (() => { var q = {}; q['ab'] = function () { return new Error('e'); }; return q['ab'](); })());
show('array elem', (() => { var q = [function () { return new Error('e'); }]; return q[0](); })());
show('arg fn', ((x) => x())(function () { return new Error('e'); }));
show('returned fn', (() => () => new Error('e'))()());
show('returned fn2', (function outer() { return function () { return new Error('e'); }; })()());
show('default', (() => { const { a = function () { return new Error('e'); } } = {}; return a(); })());
show('logical', (() => { let a; a ||= function () { return new Error('e'); }; return a(); })());
show('cond', (() => { let a = true ? function () { return new Error('e'); } : 0; return a(); })());
show('paren', (() => { let a = (function () { return new Error('e'); }); return a(); })());
show('comma', (() => { let a = (0, function () { return new Error('e'); }); return a(); })());
show('new anon', (() => { var q = function () { this.e = new Error('e'); }; return new q().e; })());
show('new anon2', new (function () { this.e = new Error('e'); })().e);
show('new prop', (() => { var q = {}; q.z = function () { this.e = new Error('e'); }; return new q.z().e; })());
show('new anon class', new (class { constructor() { this.e = new Error('e'); } })().e);
show('new anon class field', new (class { e = new Error('e'); })().e);
show('anon class method', new (class { m() { return new Error('e'); } })().m());
show('anon class static', (class { static m() { return new Error('e'); } }).m());
// renamed
{ function r1() { return new Error('e'); } Object.defineProperty(r1, 'name', { value: 'renamed' }); show('renamed', r1()); show('renamed m', ({ r1 }).r1()); }
{ function r1() { return new Error('e'); } Object.defineProperty(r1, 'name', { value: '' }); show('renamed empty', r1()); show('renamed empty m', ({ r1 }).r1()); }
{ function r1() { return new Error('e'); } Object.defineProperty(r1, 'name', { value: 5 }); show('renamed num', r1()); }
{ function r1() { return new Error('e'); } Object.defineProperty(r1, 'name', { get() { return 'zz'; } }); show('renamed getter', r1()); }
{ function r1() { return new Error('e'); } delete r1.name; show('name deleted', r1()); }
{ class K { constructor() { this.e = new Error('e'); } static name = 'KK'; } show('class name static', new K().e); show('  type', (() => { K.prototype.q = E; return new K().q(); })()); }
{ class K { constructor() { this.e = new Error('e'); } static name() { } } show('class name method', new K().e); }
// receivers' type names
{ const o = { [Symbol.toStringTag]: 'Tag', E }; show('tag own', o.E()); }
{ const o = Object.create({ [Symbol.toStringTag]: 'PTag', E }); show('tag proto', o.E()); }
{ const o = { get [Symbol.toStringTag]() { return 'GTag'; }, E }; show('tag getter', o.E()); }
{ class T { get [Symbol.toStringTag]() { return 'CT'; } } T.prototype.E = E; show('class tag getter', new T().E()); }
{ class T { } T.prototype[Symbol.toStringTag] = 'CT'; T.prototype.E = E; show('class tag', new T().E()); }
{ class T { } class U extends T { } T.prototype.E = E; show('subclass', new U().E()); }
{ function F() { } F.prototype.E = E; show('function ctor', new F().E()); show('proto itself', F.prototype.E()); const x = new F(); x.constructor = function Z() { }; show('own ctor', x.E()); F.prototype = { E }; show('proto replaced', new F().E()); }
{ function F() { } F.prototype = { constructor: 5, E }; show('ctor num', new F().E()); }
{ const F = function () { }; F.prototype.E = E; show('anon named ctor', new F().E()); }
{ const o = { F: null }; o.F = function () { }; o.F.prototype.E = E; show('anon prop ctor', new o.F().E()); }
{ const x = new (function () { })(); x.E = E; show('anon ctor', x.E()); }
{ function A() { } function B() { } B.prototype = new A(); B.prototype.constructor = B; B.prototype.E = E; show('old inherit', new B().E()); show('old inherit proto', B.prototype.E()); }
{ function A() { } function B() { } B.prototype = Object.create(A.prototype); B.prototype.E = E; show('old inherit no ctor', new B().E()); }
{ const o = Object.create({ constructor: function Zed() { }, E }); show('create with ctor', o.E()); }
{ const o = Object.create(Object.create(null)); o.E = E; show('create null null', o.E()); }
{ class T { m() { return new Error('e'); } } const x = new T(); Object.setPrototypeOf(x, { E }); show('proto set', x.E()); }
{ class T { m() { return new Error('e'); } } show('T.prototype.m()', T.prototype.m()); show('T.prototype.m.call({})', T.prototype.m.call({})); show('T.prototype.m.call(null)', T.prototype.m.call(null)); }
{ const f = E.bind({}); show('bound', f()); const g = E.bind(null); show('bound null', g()); }
{ const f = E.bind([]); show('bound arr', ({ f }).f()); }
{ E.a = E; show('fn receiver', E.a()); const k = function () { }; k.E = E; show('fn receiver k', k.E()); class Q { } Q.E = E; show('class receiver', Q.E()); const bf = function zz() { }.bind(); bf.E = E; show('bound receiver', bf.E()); (() => { }).E; const ar = (() => () => { })(); ar.E = E; show('anon arrow receiver', ar.E()); const ac = (() => class { })(); ac.E = E; show('anon class receiver', ac.E()); }
{ show('Array.E', (() => { Array.E = E; const r = Array.E(); delete Array.E; return r; })()); show('Math.E', (() => { Math.EE = E; const r = Math.EE(); delete Math.EE; return r; })()); show('Error.E', (() => { Error.E = E; const r = Error.E(); delete Error.E; return r; })()); show('Date.E', (() => { Date.E = E; const r = Date.E(); delete Date.E; return r; })()); }
{ show('arr elem', [E][0]()); show('arr method', (() => { const a = []; a.E = E; return a.E(); })()); show('Array proto', (() => { Array.prototype.EE = E; const r = [].EE(); delete Array.prototype.EE; return r; })()); show('str proto', (() => { String.prototype.EE = E; const r = 'x'.EE(); delete String.prototype.EE; return r; })()); show('num proto', (() => { Number.prototype.EE = E; const r = (5).EE(); delete Number.prototype.EE; return r; })()); show('obj proto', (() => { Object.prototype.EE = E; const r = (5).EE(); const q = ({}).EE(); delete Object.prototype.EE; return q; })()); }
{ class T { static #x() { return new Error('e'); } static y() { return T.#x(); } } show('priv static', T.y()); }
{ const o = { 'a.b': E, 'a-b'() { return new Error('e'); }, 'a.c'() { return new Error('e'); } }; show('a.b', o['a.b']()); show('a-b', o['a-b']()); show('a.c', o['a.c']()); }
{ const o = { ['Object.x']() { return new Error('e'); }, if() { return new Error('e'); }, é() { return new Error('e'); }, $1() { return new Error('e'); }, _() { return new Error('e'); }, '1a'() { return new Error('e'); }, ''() { return new Error('e'); }, ' '() { return new Error('e'); }, '\u{20bb7}'() { return new Error('e'); }, 'a\\u0062'() { return new Error('e'); } }; for (const k of Object.keys(o)) show(JSON.stringify(k), o[k]()); }
})();
