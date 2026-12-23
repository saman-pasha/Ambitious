// V8's early errors for what no pattern binds: declarations, parameters, arrow functions' heads
const T = ['(c)', 'w.x', 'w[0]', 'w[i]', 'w[i + 1]', '(w.x)', '(w[0])', 'f()', '1', '"s"', 'a + 1', '-a', 'a ? b : c', '([c])', '({c})', '(c, d)', 'function () {}', '() => 1', 'x => x', 'this', 'this.x', 'new K', 'new K.x', 'a.b.c', 'a().b', '`t`', '/r/', 'null', 'null.x', 'a++', '++a', 'a?.b', 'await', 'yield', 'let', 'static', 'eval', 'c d', 'super.x', 'new.target', '#p', 'class {}', '[c].x', '({}).x', '[c][0]', 'async () => 1', 'c.x.y[1]', '(c).x', '((c))', '[(c)]', '{ v: (c) }', '[w.x]', '{ v: w.x }', '{ c() {} }', '{ get c() { return 1 } }', '{ ...w.x }', '[...w.x]', '[...(c)]', '{ ...(c) }', '{ ...[c] }', '{ ...{c} }'];
const F = [
  ['var {', t => `var { u: ${t} } = zo`], ['var {=', t => `var { u: ${t} = 5 } = zo`], ['let [', t => `let [${t}] = zo`], ['const [,', t => `const [, ${t}, z] = zo`],
  ['for of', t => `for (let { u: ${t} } of zo) ;`], ['for in', t => `for (var [${t}] in zo) ;`], ['catch', t => `try { } catch ({ u: ${t} }) { }`], ['catch [', t => `try { } catch ([${t}]) { }`],
  ['param {', t => `(function ({ u: ${t} }) { })`], ['param [=', t => `(function ([${t} = 5]) { })`], ['method', t => `({ m({ u: ${t} }) { } })`],
  ['arrow {', t => `({ u: ${t} }) => 1`], ['arrow [', t => `([${t}]) => 1`], ['arrow =', t => `([${t} = 1], q) => 1`], ['async', t => `async ({ u: ${t} }) => 1`],
  ['asgn {', t => `({ u: ${t} } = zo)`], ['asgn [', t => `[${t}] = zo`], ['asgn [=', t => `[${t} = 5] = zo`], ['var', t => `var ${t} = zo`], ['var rest', t => `var [...${t}] = zo`], ['obj rest', t => `var { ...${t} } = zo`], ['arrow rest', t => `([...${t}]) => 1`], ['param rest', t => `(function (...${t}) { })`]
];
for (const [n, f] of F) for (const t of T) {
  let r;
  try { new Function(f(t)); r = 'ok'; } catch (e) { r = e.name + ': ' + e.message.replace(/ \(line \d+\)$/, ''); }
  console.log(n + ' | ' + t + ' -> ' + r);
}
