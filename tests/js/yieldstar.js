// V8's words for a yield* that cannot be taken, by where it stands
Object.assign(globalThis, { zz: 5, zo: { z: 5, f() { return 5; }, u: undefined }, zf: () => 5, K: function () {}, nf: 5 });
const pad = 1;
const list = ['zz', '5', '-5', 'zf()', 'zo.f()', 'zo.z', 'zo.u', 'zo?.z', 'zo?.f()', 'zf?.()', 'new K()', 'new K', 'zf() || zf()', 'zz ?? zf()', '(zz, zf())', 'zz ? zf() : zf()', 'zf() + 1', '{ a: zf() }', 'zz = zf()', '[a] = zf()', '[a] = [1]', 'null', 'undefined', 'nf()', 'zo.nf()', 'new nf()', 'zz || nf()', 'nf() || zz', '(zz, nf())', 'zf()()', 'zf(1)(2)', 'zf`x`', 'await zf()', 'await zf', 'zz++', '`x${1}`.length', 'zo[zf()]', 'zo["z"]', 'function () {}', 'class {}', '() => 1', '/a/', 'this.q', 'typeof zz === 1'];
const run = async () => {
  for (const s of list) for (const [n, f] of [['ystar', x => `(async function* () { var a; yield* ${x}; })().next()`], ['await of', x => `(async function () { var a; for await (var x of ${x}) ; })()`], ['sync ystar', x => `(function* () { var a; yield* ${x}; })().next()`], ['of', x => `(function () { var a; for (var x of ${x}) ; })()`], ['spread', x => `(function () { var a; [...${x}]; })()`], ['new spread', x => `(function () { var a; new K(...${x}); })()`], ['param', x => `(function ([a] = ${x}) { })()`], ['let', x => `(function () { let [a] = ${x}; })()`]]) {
    let r;
    try { await (0, eval)(f(s)); r = 'ok'; } catch (e) { r = e.name + ': ' + e.message + ' @ ' + ((e.stack || '').split('\n').filter(l => /<anonymous>:1:/.test(l)).map(l => /:1:(\d+)/.exec(l.split('<anonymous>')[1])[1]).slice(0, 2).join(' ')); }
    console.log(n + ' ' + s + ' -> ' + r);
  }
};
run();
