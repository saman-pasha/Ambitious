// a stack's frames: receivers with a constructor or a Symbol.toStringTag of their own
Error.prepareStackTrace = (e, s) => s.map(c => [c.getFunctionName(), typeof c.getFunction(), c.getThis() === undefined ? 'undefined' : c.getThis() === globalThis ? 'GLOBAL' : typeof c.getThis(), c.isAsync()].join()).filter(l => !/processTicks|Module|node:|executeUser|wrapModule|TracingChannel/.test(l)).join(' | ');
const show = (l, e) => console.log(l + ': ' + e.stack);
(async () => {
  const inner = async () => { await null; return new Error('m'); };
  const outer = async () => (await inner());
  show('arrows', await outer());
  async function inner2() { await null; return new Error('m'); }
  async function outer2() { return await inner2(); }
  show('functions', await outer2());
  const o = { async inner3() { await null; return new Error('m'); }, async outer3() { return await this.inner3(); } };
  show('methods', await o.outer3());
  async function s1() { 'use strict'; await null; return new Error('m'); }
  async function s2() { return await s1(); }
  show('strict inner', await s2());
  async function s3() { 'use strict'; return await inner2(); }
  async function s4() { return await s3(); }
  show('strict middle', await s4());
  show('all', (await Promise.all([1, (async function al() { await null; return new Error('m'); })()]))[1]);
  async function* g() { await null; yield new Error('m'); }
  async function s5() { for await (const e of g()) return e; }
  show('async generator', await s5());
  const r = await new Promise(res => Promise.resolve().then(function th() { res(new Error('m')); }));
  show('then', r);
})();
