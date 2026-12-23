// a stack's frames: the engine's own objects as receivers
const raw = (s) => String(s).split('\n').slice(1, 2).map((x) => x.replace(/(file:\/\/)?\/[^ ():]*\/([^\/ ()]*)/g, '$2').trim()).join(' | ');
function f() { return new Error('m').stack; }
const T = {
  mapEntries: new Map([[1, 2]]).entries(), mapKeys: new Map([[1, 2]]).keys(), setValues: new Set([1]).values(), setEntries: new Set([1]).entries(), str: 'ab'[Symbol.iterator](), re: 'ab'.matchAll(/a/g), arr: [1][Symbol.iterator](),
  arrKeys: [1].keys(), ta: new Uint8Array(2).values(), helper: [1].values().map((x) => x), wrap: Iterator.from({ next() { return { done: true }; } }), gen: (function* g() { })(), agen: (async function* ag() { })(),
  weakref: new WeakRef({}), fr: new FinalizationRegistry(() => { }), prom: Promise.resolve(), wm: new WeakMap(), ab: new ArrayBuffer(2), dv: new DataView(new ArrayBuffer(2)), u8: new Uint8Array(1), big: Object(1n), sym: Object(Symbol('x')), num: Object(1), bool: Object(true), strobj: Object('s'),
  date: new Date(0), re2: /a/, args: (function () { return arguments; })(), math: Math, json: JSON, reflect: Reflect, intl: Intl, atomics: Atomics, bound: f.bind(1), cls: class A { }, arrow: () => 1, asy: async () => 1, nul: Object.create(null), objproto: Object.prototype, arrproto: Array.prototype, mapproto: Map.prototype, fnproto: Function.prototype, itproto: Object.getPrototypeOf(Object.getPrototypeOf([][Symbol.iterator]())),
  errproto: Error.prototype, err: new RangeError('x'), agg: new AggregateError([]), dateproto: Date.prototype, reproto: RegExp.prototype, promproto: Promise.prototype, symproto: Symbol.prototype,
};
for (const k in T) { let r; try { r = raw(f.call(T[k])); } catch (e) { r = 'threw ' + e.message; } console.log(k + ': ' + r); }
