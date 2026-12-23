// a stack's async frames: await, the combinators, then, async generators
// (node wraps a classic file in a function of its own: its frame made V8's)
{ const log = console.log; console.log = (...a) => log(...a.map((x) => typeof x === 'string' ? x.replace(/Object\.<anonymous> \((\S+\.js:\d+:\d+)\)/g, '$1') : x)); }
const cut = (s) => String(s).split('\n').slice(1).filter((x) => !/node:internal/.test(x)).map((x) => x.replace(/(file:\/\/)?\/[^ ():]*\/([^\/ ()]*)/g, '$2').trim()).join(' | ');
const show = (l, e) => console.log(l + ': ' + (e ? cut(e.stack) : 'none'));
const tick = () => new Promise((r) => setTimeout(r, 1));
async function thrower() { throw new Error('e'); }
async function late() { await null; throw new Error('e'); }
async function late2() { await tick(); throw new Error('e'); }
async function outer(f) { await f(); }
async function outer2(f) { return await f(); }
async function noawait(f) { return f(); }
const o = { async m(f) { await f(); }, a: async (f) => { await f(); } };
class A { async m(f) { await f(); } static async s(f) { await f(); } }
async function* ag(f) { await f(); yield 1; }
async function* ag2(f) { yield* ag(f); }
(async () => {
  const t = async (l, f) => { try { await f(); } catch (e) { show(l, e); } };
  await t('thrower', () => thrower());
  await t('late', () => late());
  await t('late2', () => late2());
  await t('outer thrower', () => outer(thrower));
  await t('outer late', () => outer(late));
  await t('outer late2', () => outer(late2));
  await t('outer2 late', () => outer2(late));
  await t('noawait late', () => noawait(late));
  await t('nested', () => outer(() => outer(() => outer(late))));
  await t('o.m', () => o.m(late));
  await t('o.a', () => o.a(late));
  await t('A.m', () => new A().m(late));
  await t('A.s', () => A.s(late));
  await t('Promise.all', () => Promise.all([1, late()]));
  await t('Promise.all in outer', () => outer(() => Promise.all([1, 2, late()])));
  await t('Promise.allSettled', () => Promise.allSettled([1, late()]).then((r) => { throw r[1].reason; }));
  await t('Promise.any', () => Promise.any([late()]));
  await t('Promise.any inner', () => Promise.any([late()]).catch((e) => { throw e.errors[0]; }));
  await t('Promise.race', () => Promise.race([late(), tick()]));
  await t('then', () => late().then(() => 1));
  await t('then then', () => late().then(() => 1).then(() => 2));
  await t('catch rethrow', () => late().catch((e) => { throw e; }));
  await t('finally', () => late().finally(() => 1));
  await t('then cb', () => Promise.resolve().then(() => { throw new Error('e'); }));
  await t('then cb named', () => Promise.resolve().then(function cbn() { throw new Error('e'); }));
  await t('then cb nested', () => Promise.resolve().then(() => outer(late)));
  await t('async gen', async () => { for await (const x of ag(late)); });
  await t('async gen direct', async () => { await ag(late).next(); });
  await t('async gen yield*', async () => { for await (const x of ag2(late)); });
  await t('new Promise', () => new Promise((r, j) => { late().then(r, j); }));
  await t('new Promise ctor throw', () => new Promise(() => { throw new Error('e'); }));
  await t('microtask', () => new Promise((r, j) => queueMicrotask(() => j(new Error('e')))));
  await t('thenable', () => ({ then(r, j) { j(new Error('e')); } }));
  await t('await thenable', async () => { await { then(r, j) { j(new Error('e')); } }; });
  await t('arrow anon', async () => { await late(); });
  await t('after await', async () => { await null; await late(); });
  await t('resolve', () => Promise.resolve(late()));
  await t('for await array', async () => { for await (const x of [late()]); });
  await t('await in args', async () => { String(await late()); });
  await t('sync inside async', async () => { await null; (function inner() { throw new Error('e'); })(); });
  await t('sync inside outer', () => outer(async function named() { await null; [1].map(function cb() { throw new Error('e'); }); }));
  await t('iife async', () => (async () => { await late(); })());
  await t('deep 15', async function deep(n) { if (n === undefined) n = 15; if (n === 0) await late(); else await deep(n - 1); });
  Error.stackTraceLimit = 3; await t('deep limit 3', async function deep(n) { if (n === undefined) n = 15; if (n === 0) await late(); else await deep(n - 1); });
})();
