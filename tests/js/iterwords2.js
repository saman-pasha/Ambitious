// V8's words for what cannot be iterated or taken apart: contexts by expressions
const X = ['zf()', 'zo.f()', 'zh()()', 'zh().z', 'zh().z()', 'new K()', 'new zo.K()', 'new K', 'zo.f', 'zz', 'this', '5', '-5', '!0', '"x".length', 'zo[0]', 'zo["f"]()', 'zo?.f()', 'zo?.z', 'zf?.()', 'zf() || zf()', 'zz || zf()', 'zz && zz', 'zz ? zf() : zf()', '(zf())', '(zz)', '(zo.f())', '((zz))',
  'zf() + 1', 'zz + zf()', '1 + zz', '-zz', 'typeof 1 && 5', 'void 0', 'zz++', 'zz = 5', 'zz = zf()', '{}', '{ a: zf() }', 'function () { }', '() => 1', 'class { }', 'class Q { m() { } }', '/x/', 'zo.f(zf())', 'zf(zo.f())', 'zf`x`', '(zz, zf())', '(zf(), zz)', 'zf().a', 'zh().a.b', 'null', 'undefined', 'true', 'Symbol()', 'Symbol.iterator', 'zo.f().g()', 'zo.g.h()', 'zo.g.h().i', 'new (zo.g.K)()', 'new zo.g.K(zf())', '`x`.length', '1n', 'zo[zf()]', 'zo[zz]()', 'Math.max(1, 2)', 'parseInt("7")', 'NaN', 'zz ?? zf()', 'zo.f() ?? 1', 'async () => 1', 'import.meta', 'zf() ? 5 : zf()', 'delete zo.q', 'zz == zf()', '+zf()', 'zz.y', 'zz.y.z', '[].x', '[1].length', '({}).x', '({ x: 5 }).x', '(() => 5)()', '(function () { return 5; })()', 'zo.h(...[1])', 'zf(...[1])', 'new K(...[1])'];
const C = [(x) => `var [a] = ${x}`, (x) => `var a; [a] = ${x}`, (x) => `[...${x}]`, (x) => `for (var x of ${x}) ;`, (x) => `(([a] = ${x}) => 1)()`, (x) => `var { u: [a] = ${x} } = {}`, (x) => `var [[a] = ${x}] = []`, (x) => `var {} = ${x}`, (x) => `var { a } = ${x}`, (x) => `var { u: { a } = ${x} } = {}`, (x) => `(({ a } = ${x}) => 1)()`, (x) => `zf(...${x})`, (x) => `(function* () { yield* ${x}; })().next()`, (x) => `const [a] = ${x}, b = 1`];
const pre = (v) => `var zf = function () { return ${v}; }, zz = ${v}, zh = () => zf, K = class { }, zo = { f: zf, 0: ${v}, K, h: zf, g: { h: zf, K } }; `;
for (const v of ['5', 'null']) for (const x of X) for (const c of C) {
  const s = c(x), p = pre(v);
  let r;
  try { (0, eval)(p + s); r = 'ok'; } catch (e) {
    const at = String(e.stack).split('\n').filter((l) => /<anonymous>:\d+:\d+/.test(l)).map((l) => +/(\d+)\)?$/.exec(l)[1]);
    r = e.name + ': ' + e.message + '  @ ' + at.map((c) => c - p.length).join(' ');
  }
  if (r !== 'ok') console.log(s + '  [' + v + ']  ' + r);
}
