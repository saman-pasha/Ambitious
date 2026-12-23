// recursion through the engine's own functions, each kind to V8's depth (at least four fifths of what node 22 reaches on its
// own stack), then V8's RangeError and the script going on; then chains of 100,000 (proxies, prototypes, nested arrays) that
// the engine walks itself: V8's answer, never a crash
let n = 0;
const kinds = {
  plain() { n++; kinds.plain(); },
  map() { n++; [1].map(kinds.map); },
  forEach() { n++; [1].forEach(kinds.forEach); },
  filter() { n++; [1].filter(kinds.filter); },
  reduce() { n++; [1, 2].reduce(kinds.reduce); },
  some() { n++; [1].some(kinds.some); },
  find() { n++; [1].find(kinds.find); },
  sort() { n++; [2, 1].sort(kinds.sort); },
  flatMap() { n++; [1].flatMap(kinds.flatMap); },
  from() { n++; Array.from([1], kinds.from); },
  arrow: () => { n++; [1].map(() => kinds.arrow()); },
  getter() { const o = { get x() { n++; return o.x; } }; o.x; },
  setter() { const o = { set x(v) { n++; o.x = v; } }; o.x = 1; },
  toJSON() { const o = { toJSON() { n++; return JSON.stringify(o); } }; JSON.stringify(o); },
  replacer() { const f = (k, v) => { n++; return JSON.stringify({ a: 1 }, f); }; JSON.stringify({ a: 1 }, f); },
  reviver() { const f = (k, v) => { n++; return JSON.parse('{"a":1}', f); }; JSON.parse('{"a":1}', f); },
  valueOf() { const o = { valueOf() { n++; return +o; } }; +o; },
  valueOf2() { const o = { valueOf() { n++; return o + 1; } }; o + 1; },
  toString() { const o = { toString() { n++; return `${o}`; } }; `${o}`; },
  toPrim() { const o = { [Symbol.toPrimitive]() { n++; return `${o}`; } }; `${o}`; },
  join() { const o = { toString() { n++; return [o].join(); } }; [o].join(); },
  proxyGet() { const p = new Proxy({}, { get(t, k) { n++; return p.x; } }); p.x; },
  proxySet() { const p = new Proxy({}, { set(t, k, v) { n++; p.x = v; return true; } }); p.x = 1; },
  proxyHas() { const p = new Proxy({}, { has(t, k) { n++; return 'x' in p; } }); 'x' in p; },
  proxyApply() { const p = new Proxy(function () {}, { apply() { n++; return p(); } }); p(); },
  proxyConstruct() { const p = new Proxy(function () {}, { construct() { n++; return new p(); } }); new p(); },
  call() { n++; kinds.call.call(null); },
  apply() { n++; kinds.apply.apply(null, []); },
  bound() { const f = function () { n++; b(); }; const b = f.bind(null); b(); },
  reflect() { const f = function () { n++; Reflect.apply(f, null, []); }; f(); },
  reflectConstruct() { const f = function () { n++; Reflect.construct(f, []); }; new f(); },
  construct() { const f = function () { n++; new f(); }; new f(); },
  cls() { class A { constructor() { n++; new A(); } } new A(); },
  derived() { class B { constructor() { n++; new A(); } } class A extends B { constructor() { super(); } } new A(); },
  iterator() { const o = { [Symbol.iterator]() { n++; return [...o][0]; } }; [...o]; },
  gen() { function* g() { n++; yield* g(); } g().next(); },
  genFor() { function* g() { n++; for (const x of g()) yield x; } g().next(); },
  genSpread() { function* g() { n++; yield [...g()]; } [...g()]; },
  replace() { const f = () => { n++; return 'a'.replace(/a/, f); }; 'a'.replace(/a/, f); },
  replaceStr() { const f = () => { n++; return 'a'.replace('a', f); }; 'a'.replace('a', f); },
  evalDirect() { globalThis.ev = () => { n++; eval('ev()'); }; ev(); },
  evalIndirect() { globalThis.ev2 = () => { n++; (0, eval)('ev2()'); }; ev2(); },
  hasInstance() { const C = { [Symbol.hasInstance]() { n++; return ({}) instanceof C; } }; ({}) instanceof C; },
  mapForEach() { const m = new Map([[1, 1]]); const f = () => { n++; m.forEach(f); }; f(); },
  setForEach() { const m = new Set([1]); const f = () => { n++; m.forEach(f); }; f(); },
  typedMap() { const m = new Uint8Array(1); const f = () => { n++; m.map(f); return 0; }; f(); },
  then() { const o = { get then() { n++; return o.then; } }; o.then; },
  taggedTemplate() { const f = () => { n++; f`x`; }; f(); },
  optional() { const f = () => { n++; f?.(); }; f(); },
  defineProperty() { const f = () => { n++; Object.defineProperty({}, 'x', { get value() { return f(); } }); }; f(); },
  assign() { const o = { get a() { n++; return Object.assign({}, o); } }; o.a; },
  spreadObj() { const o = { get a() { n++; return { ...o }; } }; o.a; },
  entries() { const o = { get a() { n++; return Object.entries(o); } }; o.a; },
  errorStack() { const f = () => { n++; const e = new Error({ toString() { return f(); } }); }; f(); },
};
const depths = { plain: 9100, map: 2700, forEach: 3100, filter: 2200, reduce: 3000, some: 3100, find: 3100, sort: 1700, flatMap: 2100, from: 2700, arrow: 2000, getter: 2500, setter: 2500, toJSON: 200, replacer: 200, reviver: 460, valueOf: 3400, valueOf2: 2700, toString: 3800, toPrim: 3700, join: 2300, proxyGet: 2400, proxySet: 430, proxyHas: 2000, proxyApply: 3700, proxyConstruct: 2700, call: 8300, apply: 7700, bound: 10000, reflect: 7100, reflectConstruct: 4500, construct: 3800, cls: 3800, derived: 1700, iterator: 3500, gen: 3800, genFor: 3200, genSpread: 2500, replace: 680, replaceStr: 3100, evalDirect: 3300, evalIndirect: 900, hasInstance: 5000, mapForEach: 3400, setForEach: 3400, typedMap: 2500, then: 2500, taggedTemplate: 8300, optional: 10000, defineProperty: 530, assign: 550, spreadObj: 460, entries: 580, errorStack: 620 };
for (const k in kinds) {
  n = 0;
  let r = 'no error';
  try { kinds[k](); } catch (e) { r = e instanceof RangeError ? e.message : 'other ' + e; }
  console.log(k + ':', n >= depths[k] ? depths[k] + ' at least' : 'only ' + n, r);
}
const N = 100000;
const chains = {
  proxyGetChain() { let p = { x: 1 }; for (let i = 0; i < N; i++) p = new Proxy(p, {}); return p.x; },
  proxyHasChain() { let p = { x: 1 }; for (let i = 0; i < N; i++) p = new Proxy(p, {}); return 'x' in p; },
  proxyKeysChain() { let p = { x: 1 }; for (let i = 0; i < N; i++) p = new Proxy(p, {}); return Object.keys(p).length; },
  proxyTypeof() { let p = () => 1; for (let i = 0; i < N; i++) p = new Proxy(p, {}); return typeof p; },
  proxyAsProto() { let p = { x: 1 }; for (let i = 0; i < N; i++) p = Object.create(new Proxy(p, {})); return p.x; },
  proxyForIn() { let p = { x: 1 }; for (let i = 0; i < N; i++) p = new Proxy(p, {}); let k = ''; for (const q in p) k += q; return k; },
  proxyInstanceof() { let p = class {}; for (let i = 0; i < N; i++) p = new Proxy(p, {}); return ({}) instanceof p; },
  proxyJson() { let p = { x: 1 }; for (let i = 0; i < N; i++) p = new Proxy(p, {}); return JSON.stringify(p); },
  proxyToString() { let p = { x: 1 }; for (let i = 0; i < N; i++) p = new Proxy(p, {}); return String(p); },
  boundChain() { let f = () => 1; for (let i = 0; i < N; i++) f = f.bind(null); return f(); },
  boundArgs() { let f = (...a) => a.length; for (let i = 0; i < 20000; i++) f = f.bind(null, i); return f(); },
  boundNew() { let f = class {}; for (let i = 0; i < N; i++) f = f.bind(null); return typeof new f(); },
  boundInstanceof() { let f = class {}; for (let i = 0; i < N; i++) f = f.bind(null); return ({}) instanceof f; },
  protoChain() { let o = { x: 1 }; for (let i = 0; i < N; i++) o = Object.create(o); return o.x; },
  protoMiss() { let o = { x: 1 }; for (let i = 0; i < N; i++) o = Object.create(o); return o.y; },
  protoSet() { let o = { x: 1 }; for (let i = 0; i < N; i++) o = Object.create(o); o.z = 1; return o.z; },
  protoForIn() { let o = { x: 1 }; for (let i = 0; i < N; i++) o = Object.create(o); let k = ''; for (const q in o) k += q; return k; },
  arrJoin() { let a = []; for (let i = 0; i < N; i++) a = [a]; return a.join().length; },
  arrFlat() { let a = [7]; for (let i = 0; i < N; i++) a = [a]; return a.flat(Infinity).length; },
  jsonNest() { let a = []; for (let i = 0; i < N; i++) a = [a]; return JSON.stringify(a).length; },
  jsonNestObj() { let a = {}; for (let i = 0; i < N; i++) a = { a }; return JSON.stringify(a).length; },
  jsonParse() { let v = JSON.parse('['.repeat(N) + ']'.repeat(N)), n = 0; while (v) { v = v[0]; n++; } return n; },
  jsonParseObj() { let v = JSON.parse('{"a":'.repeat(N) + '1' + '}'.repeat(N)), n = 0; while (v.a) { v = v.a; n++; } return n; },
  jsonReviver() { return typeof JSON.parse('['.repeat(N) + ']'.repeat(N), (k, v) => v); },
  ropeLeft() { let s = ''; for (let i = 0; i < N; i++) s = s + 'ab'; return s.charCodeAt(5) + s.length; },
  ropeRight() { let s = ''; for (let i = 0; i < N; i++) s = 'ab' + s; return s.charCodeAt(5) + s.length; },
  thenChain() { let p = Promise.resolve(1); for (let i = 0; i < N; i++) p = p.then((x) => x); p.then((x) => console.log('thenChain settled ' + x)); return 'made'; },
  resolveChain() { let r0, p = new Promise((r) => { r0 = r; }); for (let i = 0; i < N; i++) { const q = p; p = new Promise((r) => r(q)); } p.then((x) => console.log('resolveChain settled ' + x)); r0(3); return 'made'; },
  helperChain() { let it = [1].values(); for (let i = 0; i < N; i++) it = it.map((x) => x); return it.next().value; },
  helperFlat() { let it = [1].values(); for (let i = 0; i < N; i++) { const q = it; it = [1].values().flatMap(() => q); } return it.next().value; },
  genNest() { function* g(q) { yield* q; } let it = g([1]); for (let i = 0; i < 20000; i++) it = g(it); return it.next().value; },
  errorCause() { let e = new Error('x'); for (let i = 0; i < N; i++) e = new Error('y', { cause: e }); return String(e.stack).split('\n')[0]; },
  aggregate() { let e = new Error('x'); for (let i = 0; i < N; i++) e = new AggregateError([e], 'y'); return String(e.stack).split('\n')[0]; },
};
// (where V8's stack is too small and the engine's may do: either answer)
const may = { proxyGetChain: '1', proxyHasChain: 'true', proxyKeysChain: '1', proxyAsProto: '1', proxyForIn: 'x', proxyInstanceof: 'false', proxyJson: '{"x":1}',
  proxyToString: '[object Object]', boundInstanceof: 'false', arrFlat: '1', jsonNest: '200002', jsonNestObj: '600002', jsonReviver: 'object' };
for (const k in chains) {
  let r;
  try { r = String(chains[k]()); } catch (e) { r = e.name + ': ' + e.message; }
  if (k in may && (r === may[k] || r === 'RangeError: Maximum call stack size exceeded')) r = 'V8\'s RangeError, or ' + may[k];
  console.log(k + ':', r);
}
