// Array.fromAsync: the order of its steps, and how it closes its iterator
const out = [];
const log = (...a) => out.push(a.map((x) => x instanceof Error ? x.name + ': ' + x.message : Array.isArray(x) ? JSON.stringify(x) : String(x)).join(' '));
const wait = (v, n) => { let p = Promise.resolve(v); for (let i = 0; i < n; i++) p = p.then((x) => x); return p; };
const mk = (kind, o) => {
  const d = Object.getOwnPropertyDescriptor(o, 'next');
  if (d && d.value) { let n = 0; const f = d.value; o.next = function (...a) { if (++n > 12) { if (n === 13) log('  LOOP'); return kind === Symbol.iterator ? { done: true } : new Promise(() => { }); } return f.apply(this, a); }; }
  const r = Object.getOwnPropertyDescriptor(o, 'return');
  if (r && typeof r.value === 'function') { let n = 0; const f = r.value; o.return = function (...a) { if (++n > 2) { log('  LOOP'); return kind === Symbol.iterator ? {} : new Promise(() => { }); } return f.apply(this, a); }; }
  return { [kind]() { log('  open'); return o; } };
};
const A = Symbol.asyncIterator, S = Symbol.iterator;
function C(...a) { log('  C', a.length); }
const cases = {
  'order async': () => Array.fromAsync.call(C, { get [A]() { log('  get async'); return function () { log('  open'); return { get next() { log('  get next'); return () => { log('  next'); return { done: true }; }; } }; }; } }, (x) => x),
  'order sync': () => Array.fromAsync.call(C, { get [A]() { log('  get async'); }, get [S]() { log('  get sync'); return function () { log('  open'); return { get next() { log('  get next'); return () => { log('  next'); return { done: true }; }; } }; }; } }),
  'order like': () => Array.fromAsync.call(C, { get [A]() { log('  get async'); }, get [S]() { log('  get sync'); }, get length() { log('  get length'); return 1; }, get 0() { log('  get 0'); return 5; } }),
  'bad map before null': () => Array.fromAsync(null, 5),
  'ctor throws, iterator': () => Array.fromAsync.call(function () { throw new Error('ct'); }, mk(A, { next() { log('  next'); }, return() { log('  return'); } })),
  'no return method, async': () => Array.fromAsync(mk(A, { next() { return { done: false }; } }), () => { throw new Error('m'); }),
  'no return method, sync': () => Array.fromAsync(mk(S, { next() { return { done: false }; } }), () => { throw new Error('m'); }),
  'return null, async': () => Array.fromAsync(mk(A, { next() { return { done: false }; }, return: null }), () => { throw new Error('m'); }),
  'return not callable, async': () => Array.fromAsync(mk(A, { next() { return { done: false }; }, return: 5 }), () => { throw new Error('m'); }),
  'return not callable, sync': () => Array.fromAsync(mk(S, { next() { return { done: false }; }, return: 5 }), () => { throw new Error('m'); }),
  'return getter throws, async': () => Array.fromAsync(mk(A, { next() { return { done: false }; }, get return() { throw new Error('rg'); } }), () => { throw new Error('m'); }),
  'return getter throws, sync': () => Array.fromAsync(mk(S, { next() { return { done: false }; }, get return() { throw new Error('rg'); } }), () => { throw new Error('m'); }),
  'return rejects, async': () => Array.fromAsync(mk(A, { next() { return { done: false }; }, return() { log('  return'); return Promise.reject(new Error('rr')); } }), () => { throw new Error('m'); }),
  'return rejects, sync': () => Array.fromAsync(mk(S, { next() { return { done: false }; }, return() { log('  return'); return { value: Promise.reject(new Error('rr')) }; } }), () => { throw new Error('m'); }),
  'return throws, sync': () => Array.fromAsync(mk(S, { next() { return { done: false }; }, return() { log('  return'); throw new Error('rt'); } }), () => { throw new Error('m'); }),
  'return number, async': () => Array.fromAsync(mk(A, { next() { return { done: false }; }, return() { log('  return'); return 5; } }), () => { throw new Error('m'); }),
  'return number, sync': () => Array.fromAsync(mk(S, { next() { return { done: false }; }, return() { log('  return'); return 5; } }), () => { throw new Error('m'); }),
  'next rejects, async': () => Array.fromAsync(mk(A, { next() { return Promise.reject(new Error('nr')); }, return() { log('  return'); return {}; } })),
  'next throws, async': () => Array.fromAsync(mk(A, { next() { throw new Error('nt'); }, return() { log('  return'); return {}; } })),
  'next throws, sync': () => Array.fromAsync(mk(S, { next() { throw new Error('nt'); }, return() { log('  return'); return {}; } })),
  'next throws second, async': () => { let i = 0; return Array.fromAsync(mk(A, { next() { if (i++) throw new Error('nt'); return { value: 1 }; }, return() { log('  return'); return {}; } })); },
  'result no object, async': () => Array.fromAsync(mk(A, { next() { return 7; }, return() { log('  return'); return {}; } })),
  'result no object, sync': () => Array.fromAsync(mk(S, { next() { return 7; }, return() { log('  return'); return {}; } })),
  'result undefined, async': () => Array.fromAsync(mk(A, { next() { }, return() { log('  return'); return {}; } })),
  'define fails, async': () => Array.fromAsync.call(function () { return Object.freeze({}); }, mk(A, { next() { return { value: 1 }; }, return() { log('  return'); return {}; } })),
  'define fails, sync': () => Array.fromAsync.call(function () { return Object.freeze({}); }, mk(S, { next() { return { value: 1 }; }, return() { log('  return'); return {}; } })),
  'length fails, async': () => Array.fromAsync.call(function () { return Object.defineProperty({}, 'length', { value: 0 }); }, mk(A, { next() { return { done: 1 }; }, return() { log('  return'); return {}; } })),
  'value rejects, sync': () => Array.fromAsync(mk(S, { next() { return { value: Promise.reject(new Error('vr')) }; }, return() { log('  return'); return {}; } })),
  'value a promise, async': () => { let i = 0; return Array.fromAsync(mk(A, { next() { return { value: Promise.resolve(++i), done: i > 2 }; } })).then((r) => [r.length, r[0] instanceof Promise, typeof r[0]]); },
  'value a rejected promise, async': () => { let i = 0; return Array.fromAsync(mk(A, { next() { return i++ ? { done: true } : { value: Promise.reject(new Error('av')) }; }, return() { log('  return'); return {}; } })).then((r) => { r[0] && r[0].catch && r[0].catch(() => { }); return [r.length, typeof r[0]]; }); },
  'next gets this': () => { const o = { next() { log('  this', this === o); return { done: true }; } }; return Array.fromAsync(mk(A, o)); },
  'next read once': () => { let n = 0; return Array.fromAsync(mk(A, { get next() { n++; let i = 0; return () => ({ value: i, done: i++ > 2 }); } })).then((r) => [n, r]); },
  'array-like getter throws': () => Array.fromAsync({ length: 2, 0: 1, get 1() { throw new Error('g1'); } }),
  'array-like value rejects': () => Array.fromAsync({ length: 2, 0: Promise.reject(new Error('v0')), get 1() { log('  g1'); return 2; } }),
  'array-like define fails': () => Array.fromAsync.call(function () { return Object.freeze({}); }, { length: 1, 0: 1 }),
  'array-like length fails': () => Array.fromAsync.call(function () { return Object.defineProperty({}, 'length', { value: 0 }); }, { length: 0 }),
  'array-like ctor': () => Array.fromAsync.call(C, { length: 3 }).then((r) => JSON.stringify(r)),
  'array-like Array': () => Array.fromAsync({ length: 3 }).then((r) => [r.length, 0 in r]),
  'object proto thenable': () => Array.fromAsync(Object.create({ then(f) { log('  then'); f(1); } }, { length: { value: 1 }, 0: { value: 9 } })),
  'async gen closed': () => Array.fromAsync((async function* () { try { yield 1; } finally { log('  finally'); } })(), () => { throw new Error('m'); }),
  'gen closed': () => Array.fromAsync((function* () { try { yield 1; } finally { log('  finally'); } })(), () => { throw new Error('m'); }),
  'gen yields a rejection': () => Array.fromAsync((function* () { try { yield Promise.reject(new Error('yr')); } finally { log('  finally'); } })()),
  'for await, sync iterator, value rejects': async () => { for await (const x of mk(S, { next() { return { value: Promise.reject(new Error('fv')) }; }, return() { log('  return'); return {}; } })); },
  'for await, gen yields a rejection': async () => { for await (const x of (function* () { try { yield Promise.reject(new Error('yr')); } finally { log('  finally'); } })()); },
  'yield*, sync iterator, value rejects': async () => { for await (const x of (async function* () { yield* mk(S, { next() { return { value: Promise.reject(new Error('fv')) }; }, return() { log('  return'); return {}; } }); })()); },
};
(async () => {
  for (const name in cases) {
    let r, k = 'resolved';
    try { r = await Promise.race([cases[name](), wait('PENDING', 200)]); } catch (e) { r = e; k = 'rejected'; }
    log(name, '->', r === 'PENDING' ? '' : k, r);
  }
  console.log(out.join('\n'));
})();
if (typeof process === 'object') process.on('unhandledRejection', (e) => out.push('unhandled ' + e.message));
