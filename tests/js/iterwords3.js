// V8's words for patterns' keys and names
const N = ['{ c = 5 }', '{ u: c = 5 }', '{ u: c }', '{ u: [c] = zz }', '{ u: { c } = zz }', '{ u: {} = zz }', '{ "u": c = 5 }', '{ ["u"]: c = 5 }', '{ 0: c = 5 }', '{ c = 5, d }', '{ d, c = 5 }', '{ u: (c) }', '{ u: (c) = 5 }', '{ u: w.x }', '{ u: w.x = 5 }', '{ u: w[0] }', '{ u: w[0] = 5 }', '{ u: (w.x) }', '{ c = zf() }', '{ u: c = () => 1 }', '{ u: { ...c } = zz }', '{ u: [] = zz }', '{ u: { c = 5 } = zz }', '{ u: { d: c = 5 } }', '{ u: { d: c = 5 } = zz }', '{ u: { d: [c] = zz } = zz }', '{ u: { d: { c } = zz } = zz }'];
const C = [(p) => `var ${p} = zo`, (p) => `var c, d, w = {}; (${p} = zo)`, (p) => `((${p}) => 1)(zo)`, (p) => `((${p} = zo) => 1)()`, (p) => `for (var ${p} of [zo]) ;`, (p) => `var c, d, w = {}; for (${p} of [zo]) ;`, (p) => `try { throw zo; } catch (${p}) { }`];
const pre = (v, o) => `var zz = ${v}, zo = ${o}, zf = () => zz; `;
for (const [v, o] of [['null', 'null'], ['undefined', '{ u: null }'], ['null', '{ }'], ['{}', '{}'], ['null', '{ u: { d: null } }']]) for (const p of N) for (const c of C) {
  const s = c(p), h = pre(v, o);
  let r;
  try { (0, eval)('{ ' + h + s + ' }'); r = 'ok'; } catch (e) {
    const at = String(e.stack).split('\n').filter((l) => /<anonymous>:\d+:\d+/.test(l)).map((l) => +/(\d+)\)?$/.exec(l)[1]);
    r = e.name + ': ' + e.message + '  @ ' + at.map((c) => c - h.length - 2).join(' ');
  }
  if (r !== 'ok') console.log(s + '  [' + v + ' ' + o + ']  ' + r);
}
