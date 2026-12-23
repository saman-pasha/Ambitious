// V8's words for a pattern's value that cannot be taken apart, nested or by default
const S = ['5', 'null', 'undefined', '{}'];
const srcs = [];
for (const v of S) {
  srcs.push('var { u: [c] = ' + v + ' } = {}', 'var { u: [c] = zz } = {}', 'var { u: [c] = zz.y } = {}', 'var { u: [c] = zf() } = {}', 'var { u: { c } = ' + v + ' } = {}', 'var { u: { c } = zz } = {}', 'var { u: { c } = zz.y } = {}', 'var { u: { c } = zf() } = {}');
  srcs.push('var { u: [c] = [] } = { u: ' + v + ' }', 'var { u: { c } = {} } = { u: ' + v + ' }', 'var { u: { c } = {} } = zo', 'var { u: [c] = [] } = zo', 'var { u: { c } = zf() } = zo', 'var { u: [c] = zf() } = zo');
  srcs.push('var [[c] = ' + v + '] = []', 'var [[c] = zz] = []', 'var [{ c } = ' + v + '] = []', 'var [{ c } = zz] = []', 'var [[c] = []] = [' + v + ']', 'var [{ c } = {}] = [' + v + ']', 'var [[c]] = [' + v + ']', 'var [{ c }] = [' + v + ']', 'var [[c]] = [zz]', 'var [{ c }] = [zz]');
  srcs.push('var c; ({ u: [c] = ' + v + ' } = {})', 'var c; ({ u: { c } = ' + v + ' } = {})', 'var c; ({ u: { c } = zz } = {})', 'var c; [[c] = ' + v + '] = []', 'var c; [{ c } = ' + v + '] = []', 'var c; [{ c } = zz] = []', 'var c; ({ u: [c] } = zo)', 'var c; ({ u: { c } } = zo)');
  srcs.push('(([a] = ' + v + ') => 1)()', '(([a] = zz) => 1)()', '(([a] = zz.y) => 1)()', '(([a] = zf()) => 1)()', '(({ a } = ' + v + ') => 1)()', '(({ a } = zz) => 1)()', '(({ a } = zf()) => 1)()', '(([a]) => 1)(' + v + ')', '(({ a }) => 1)(' + v + ')', '(([a] = []) => 1)(' + v + ')', '(({ a } = {}) => 1)(' + v + ')', '(([a]) => 1)(zz)', '(({ a }) => 1)(zz)',
    '(({ u: [a] }) => 1)({})', '(({ u: { a } }) => 1)({})', '(({ u: [a] = ' + v + ' }) => 1)({})', '(({ u: { a } = ' + v + ' }) => 1)({})', '(({ u: [a] = zz }) => 1)({})', '(({ u: { a } = zz }) => 1)({})', '(([{ a }]) => 1)([])', '(([[a]]) => 1)([])', '(([{ a } = zz]) => 1)([])');
  srcs.push('for (var { u: [c] } of [zo]) ;', 'for (var { u: { c } } of [zo]) ;', 'for (var { u: { c } = zz } of [{}]) ;', 'for (var [c] of [zz]) ;', 'for (var { c } of [zz]) ;', 'try { throw zz; } catch ({ c }) { }', 'try { throw zz; } catch ([c]) { }', 'try { throw zo; } catch ({ u: [c] }) { }', 'try { throw zo; } catch ({ u: { c } }) { }',
    'var [c] = zz', 'var { c } = zz', 'var { u: { v: { c } } } = { u: zo }', 'var { u: { v: { c } } } = { u: { v: zz } }', 'var { u: { v: [c] } } = { u: { v: zz } }', 'var { ["u"]: [c] } = zo', 'var { ["u"]: { c } } = zo', 'var { "u": [c] } = zo', 'var { 5: [c] } = zo', 'var { 5: { c } } = zo', 'var { ["u"]: { c } = zz } = {}', 'var { u: { ["c"]: d } } = zo', 'var { u: { ["c"]: d } = zz } = {}', 'var { u: {} } = zo', 'var { u: {} = zz } = {}', 'var { u: [] } = zo', 'var { u: [] = zz } = {}');
  for (let i = 0; i < srcs.length; i++) if (!Array.isArray(srcs[i])) srcs[i] = [srcs[i], v];
}
for (const [s, v] of srcs) {
  let r;
  try { r = 'ok ' + (0, eval)('var zz = ' + (v === '{}' ? '({ y: ({}) })' : v) + ', zo = { u: ' + v + ' }, zf = () => (' + v + '); ' + s); } catch (e) {
    const at = String(e.stack).split('\n').filter((l) => /<anonymous>:\d+:\d+/.test(l)).map((l) => +/(\d+)\)?$/.exec(l)[1]);
    const p = ('var zz = ' + (v === '{}' ? '({ y: ({}) })' : v) + ', zo = { u: ' + v + ' }, zf = () => (' + v + '); ').length;
    r = e.name + ': ' + e.message + '  @ ' + at.map((c) => c - p).join(' ');
  }
  console.log(s + '  [' + v + ']  ' + r);
}
