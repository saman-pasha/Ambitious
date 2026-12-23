// tools/bench/idl.js -- the interfaces a browser's window has, as its scripts can see them: one line an
// interface, `NAME : PARENT | constructor | statics | members', from Chromium (Playwright's headless shell), and
// from Ambitious, so that the two can be compared name by name.
//
//   node tools/bench/idl.js > tests/chromium.idl        Chromium's
//   node tools/bench/idl.js -a > OURS.idl               Ambitious's (bin/ambitious script, the same page)
//   node tools/bench/idl.js -p > tests/pages/idl.html   the page itself, which the integ gate runs without node
//                                                       (tests/integ/idl.sh, its answer tests/ambitious.idl)
//   node tools/bench/idl.js -d tests/chromium.idl OURS.idl [NAME...]
//                                                       what the second lacks, has beyond the first, has of another
//                                                       kind or in another order; of the interfaces named, or of all
//
// The members are in the browser's own order, the one getOwnPropertyNames and for-in show; the interfaces by name.
// A member's kind: `name=' an attribute that can be set, `name' one that cannot, `name()N' a method of N required
// arguments, `name:V' a constant of value V; then its flags in braces (w writable, e enumerable, c configurable)
// where they are not the ones Web IDL gives that kind (ec, wec, e; c for @@toStringTag, wc for a symbol's method
// and for the interface itself). The constructor's: `new(N)' where `new' makes one, `none' where it
// throws "Illegal constructor". The window's own properties are the line `window', an instance's own (those a script
// cannot move to another object: isTrusted, location's) the lines `own NAME'. Of the language's own names only those
// node 22 lacks are kept: tests/js holds the rest to node.
const fs = require('fs');
const os = require('os');
const path = require('path');

// the page: it runs in either browser, so it is written in what both read
const PAGE = `<!DOCTYPE html><title>idl</title><body><script>
(function () {
  var get = Object.getOwnPropertyDescriptor, names = Object.getOwnPropertyNames;
  var builtins = BUILTINS;
  function flags(d, usual) {
    var f = (d.writable ? 'w' : '') + (d.enumerable ? 'e' : '') + (d.configurable ? 'c' : '');
    return f === usual ? '' : '{' + f + '}';
  }
  function kind(o, k, isStatic) {
    var d; try { d = get(o, k); } catch (e) { return null; }
    if (!d) return null;
    var n = typeof k === 'symbol' ? '@@' + (k.description || '').replace('Symbol.', '') : k;
    if (d.get || d.set) return n + (d.set ? '=' : '') + flags(d, 'ec');
    if (typeof d.value === 'function') return isStatic && d.value.prototype ? null : n + '()' + d.value.length + flags(d, typeof k === 'symbol' ? 'wc' : 'wec');
    if (typeof d.value === 'number') return n + ':' + d.value + flags(d, 'e');
    if (typeof k === 'symbol') return n + ':' + (typeof d.value === 'object' ? names(d.value || {}).join(',') : String(d.value)) + flags(d, 'c');
    return n + ':' + typeof d.value + flags(d, 'wec');
  }
  function members(o, skip, isStatic) {
    var out = [];
    names(o).forEach(function (k) { if (skip.indexOf(k) < 0) { var s = kind(o, k, isStatic); if (s) out.push(s); } });
    Object.getOwnPropertySymbols(o).forEach(function (k) { var s = kind(o, k, isStatic); if (s) out.push(s); });
    return out;
  }
  function made(f) {
    try { new f(); return 'new(0)'; } catch (e) {
      var m = String(e && e.message);
      if (/Illegal constructor/.test(m)) return 'none';
      var a = /(\\d+) arguments? required/.exec(m);
      return a ? 'new(' + a[1] + ')' : 'new(' + f.length + ')';
    }
  }
  var skipF = ['length', 'name', 'prototype', 'arguments', 'caller'];
  names(window).concat(NAMES).filter(function (n, i, l) { return l.indexOf(n) === i; }).sort().forEach(function (n) {
    if (builtins.indexOf(n) >= 0) return;
    var v; try { v = window[n]; } catch (e) { return; }
    if (typeof v === 'function' && v.prototype && /^[A-Z]|^webkit[A-Z]/.test(n)) {
      if (v.name !== n) { console.log(n + ' = ' + v.name); return; }
      var up = Object.getPrototypeOf(v.prototype), par = up && up !== Object.prototype && up.constructor ? up.constructor.name : '';
      console.log(n + (par ? ' : ' + par : '') + ' | ' + made(v) + flags(get(window, n) || {}, 'wc') + ' | ' + members(v, skipF, true).join(' ') + ' | ' + members(v.prototype, ['constructor'], false).join(' '));
    } else if (v && typeof v === 'object' && /^[A-Z]/.test(n)) console.log('namespace ' + n + ' | | ' + members(v, [], false).join(' ') + ' |');
  });
  var w = members(window, builtins, false).filter(function (s) { return !/^\\d/.test(s) && !/^[A-Z]|^webkit[A-Z].*\\(\\)|:function$/.test(s); });
  console.log('window | | | ' + w.join(' '));
  [['Event', function () { return new Event('x'); }], ['location', function () { return location; }], ['document', function () { return document; }], ['navigator', function () { return navigator; }]].forEach(function (p) {
    try { console.log('own ' + p[0] + ' | | | ' + members(p[1](), [], false).join(' ')); } catch (e) { console.log('own ' + p[0] + ' | | | throws'); }
  });
})();
</script></body>`;

// the names of the language itself, which are no interface of the page's: node's, without those it lacks
function builtins() {
  return require('vm').runInNewContext('Object.getOwnPropertyNames(globalThis)').filter((n) => n !== 'WebAssembly' && n !== 'escape');
}
const pageText = (known) => PAGE.replace('BUILTINS', JSON.stringify(builtins())).replace('NAMES', JSON.stringify(known));
function page(known) {
  const f = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'amb-idl.')), 'idl.html');
  fs.writeFileSync(f, pageText(known));
  return f;
}
async function chromiumIdl() {
  const { chromium } = require('playwright');
  const browser = await chromium.launch();
  const p = await browser.newPage({ viewport: { width: 800, height: 600 } });
  const lines = [];
  p.on('console', (m) => lines.push(m.text()));
  await p.goto('file://' + page([]), { waitUntil: 'load' });
  await browser.close();
  return lines;
}
// all of Chromium's names asked for, so that one that is there and not among the window's own names is seen
function ourIdl(known) {
  const root = path.resolve(__dirname, '../..');
  const out = require('child_process').execFileSync('sh', [path.join(root, 'bin/ambitious'), 'script', page(known)], { encoding: 'utf8', maxBuffer: 1 << 28 });
  return out.split('\n').filter((l) => /^console /.test(l)).map((l) => l.replace(/^console [a-z]* *\[\d*\] /, ''));
}
function parse(file) {
  const m = new Map();
  for (const l of fs.readFileSync(file, 'utf8').split('\n')) {
    if (!l || l[0] === '#') continue;
    const [head, make = '', statics = '', members = ''] = l.split(/ \| ?/);
    const [name, parent = ''] = head.split(' : ');
    const set = (s, pre) => s.split(' ').filter(Boolean).map((x) => pre + x);
    m.set(name, { parent, make, members: set(statics, 'static ').concat(set(members, '')) });
  }
  return m;
}
const bare = (s) => s.replace(/[=(:{].*$/, '');
function diff(a, b, only) {
  const them = parse(a), us = parse(b);
  let missing = 0, extra = 0, other = 0, whole = 0;
  for (const [n, t] of them) {
    if (only.length && !only.includes(n)) continue;
    const u = us.get(n);
    if (!u) { whole++; if (only.length) console.log(`${n}: not there`); continue; }
    const ub = new Map(u.members.map((x) => [bare(x), x])), tb = new Map(t.members.map((x) => [bare(x), x]));
    const lack = t.members.filter((x) => !ub.has(bare(x))), more = u.members.filter((x) => !tb.has(bare(x)));
    const not = t.members.filter((x) => ub.has(bare(x)) && ub.get(bare(x)) !== x).map((x) => `${ub.get(bare(x))} for ${x}`);
    if (u.parent !== t.parent) not.push(`parent ${u.parent || 'none'} for ${t.parent || 'none'}`);
    if (u.make !== t.make) not.push(`${u.make} for ${t.make}`);
    // the members both have, in the order each has them
    const order = (l, o) => l.map(bare).filter((x) => o.has(x)).join(' ');
    if (order(t.members, ub) !== order(u.members, tb)) not.push('another order');
    missing += lack.length; extra += more.length; other += not.length;
    if (lack.length) console.log(`${n}: lacks ${lack.join(' ')}`);
    if (more.length) console.log(`${n}: has beyond ${more.join(' ')}`);
    if (not.length) console.log(`${n}: ${not.join('; ')}`);
  }
  for (const n of us.keys()) if (!them.has(n) && (!only.length || only.includes(n))) console.log(`${n}: not Chromium's`);
  console.log(`-- ${whole} interfaces not there, ${missing} members missing, ${extra} beyond, ${other} of another kind`);
}

(async () => {
  const args = process.argv.slice(2);
  if (args[0] === '-d') return diff(args[1], args[2], args.slice(3));
  if (args[0] === '-p') return process.stdout.write(pageText([]) + '\n');
  const lines = args[0] === '-a' ? ourIdl([...parse(path.resolve(__dirname, '../../tests/chromium.idl')).keys()].filter((n) => /^\w+$/.test(n) && n !== 'window')) : await chromiumIdl();
  process.stdout.write(lines.map((l) => l + '\n').join(''));
})();
