// where a pattern's reads are placed, by their keys and their targets
const S = [];
for (const k of ['u', '["u"]', '[k]', '[("u")]', '[k + ""]', '[zf()]', '0', '[0]', '[n]', '[`u`]', '[`${k}`]', '[null]', '[sy]', '[o.k]', '[-1]', '[+0]', '[!0]', '[(0, k)]'])
  for (const t of ['c', '[c]', '{}', '{ x: d }', '{ ["x"]: d }', '{ ...d }', '[]', 'c = 1', '[c] = [1]', '{ x: d } = {}'])
    S.push(`var { ${k}: ${t} } = zo`, `var c, d; ({ ${k}: ${t} } = zo)`, `(({ ${k}: ${t} }) => 1)(zo)`);
for (const s of S) {
  const h = 'var k = "u", n = 0, sy = Symbol("s"), o = { k }, zf = () => k, tw = { get() { throw new Error("got"); } }, zo = Object.defineProperties({}, { u: tw, 0: tw, null: tw, [sy]: tw, "-1": tw, true: tw }); ';
  let r;
  try { (0, eval)('{ ' + h + s + ' }'); r = 'ok'; } catch (e) {
    const at = String(e.stack).split('\n').filter((l) => /<anonymous>:\d+:\d+/.test(l)).map((l) => +/(\d+)\)?$/.exec(l)[1]);
    r = e.name + ': ' + e.message + '  @ ' + at.map((c) => c - h.length - 2).join(' ');
  }
  console.log(s + '  ' + r);
}
