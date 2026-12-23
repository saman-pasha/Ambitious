// the frames of eval's code and the Function constructor's, generators', the top level's
// (node wraps a classic file in a function of its own: its frame made V8's)
{ const log = console.log; console.log = (...a) => log(...a.map((x) => typeof x === 'string' ? x.replace(/Object\.<anonymous> \((\S+\.js:\d+:\d+)\)/g, '$1') : x)); }
const raw = (s) => String(s).split('\n').slice(1).filter((x) => !/node:internal/.test(x)).map((x) => x.replace(/(file:\/\/)?\/[^ ():]*\/([^\/ ()]*)/g, '$2').trim()).join(' | ');
const show = (l, e) => console.log(l + ': ' + (e ? raw(e.stack) : 'none'));
show('top', new Error('e'));
show('eval direct', eval('new Error("e")'));
show('eval nl', eval('\n\n  new Error("e")'));
show('eval fn', eval('(function ef() { return new Error("e"); })()'));
show('eval fn kept', eval('(function ef() { return new Error("e"); })')());
show('eval anon', eval('(function () { return new Error("e"); })')());
show('eval nested', eval('eval("new Error(1)")'));
show('eval nested 3', eval('eval("eval(\'new Error(1)\')")'));
function named() { return eval('new Error("e")'); }
show('eval in fn', named());
const ob = { m() { return eval('new Error("e")'); }, a: () => eval('new Error("e")'), get g() { return eval('new Error("e")'); } };
show('eval in method', ob.m()); show('eval in arrow', ob.a()); show('eval in getter', ob.g);
class K { constructor() { this.e = eval('new Error("e")'); } m() { return eval('(() => new Error("e"))()'); } static s() { return eval('new Error("e")'); } f = eval('new Error("e")'); }
show('eval in ctor', new K().e); show('eval in class m', new K().m()); show('eval in static', K.s()); show('eval in field', new K().f);
show('indirect', (0, eval)('new Error("e")'));
show('indirect nested', (0, eval)('eval("new Error(1)")'));
show('indirect fn', (0, eval)('(function ef() { return new Error("e"); })()'));
show('eval call', eval.call(null, 'new Error("e")'));
show('Function', new Function('return new Error("e")')());
show('Function nl', new Function('a', '\nreturn new Error("e")')());
show('Function multi', new Function('a', 'b', 'c', 'return new Error("e")')());
show('Function call', Function('return new Error("e")').call({}));
show('Function method', ({ q: Function('return new Error("e")') }).q());
show('Function inner', new Function('return (function inn() { return new Error("e"); })()')());
show('Function anon inner', new Function('return (function () { return new Error("e"); })()')());
show('Function name set', (() => { const f = new Function('return new Error("e")'); return f(); })());
show('Function in fn', (function maker() { return new Function('return new Error("e")'); })()());
show('AsyncFunction', (() => { let r; const AF = (async () => { }).constructor; new AF('try { throw new Error("e") } catch (x) { this.r = x }').call(r = {}); return r.r; })());
show('GenFunction', (() => { const GF = (function* () { }).constructor; return new GF('return new Error("e")')().next().value; })());
eval('var evfn = function () { return new Error("e"); }'); show('eval var fn', evfn());
eval('function evdecl() { return new Error("e"); }'); show('eval decl', evdecl());
show('sourceURL', eval('new Error("e")\n//# sourceURL=my-src.js'));
show('sourceURL fn', eval('(function sf() { return new Error("e"); })\n//# sourceURL=my-src.js')());
show('sourceURL Function', new Function('return new Error("e")\n//# sourceURL=fsrc.js')());
show('sourceURL bad', eval('new Error("e")\n//# sourceURL=my src.js'));
show('sourceURL at', eval('new Error("e")\n//@ sourceURL=at-src.js'));
show('sourceMappingURL', eval('new Error("e")\n//# sourceMappingURL=my-src.js.map'));
function* g() { yield new Error('e'); }
show('gen', g().next().value); show('gen obj', ({ g }).g().next().value); show('gen for', [...g()][0]);
show('gen fn receiver', (() => { const it = { g }.g(); return it.next().value; })());
const og = { *gm() { yield new Error('e'); }, async am() { return new Error('e'); }, async *agm() { yield new Error('e'); } };
show('gen method', og.gm().next().value);
og.am().then((e) => show('async method', e));
og.agm().next().then((e) => show('async gen method', e.value));
Promise.resolve().then(() => show('then', new Error('e')));
queueMicrotask(() => show('microtask', new Error('e')));
if (typeof requestAnimationFrame === 'function') {
  requestAnimationFrame(() => show('raf', new Error('e')));
  document.addEventListener('zz', function () { show('listener', new Error('e')); }); document.dispatchEvent(new Event('zz'));
  document.addEventListener('zz2', function lis() { show('listener named', new Error('e')); }); document.dispatchEvent(new Event('zz2'));
  document.addEventListener('zz3', { handleEvent() { show('handleEvent', new Error('e')); } }); document.dispatchEvent(new Event('zz3'));
  document.addEventListener('zz4', () => { show('listener arrow', new Error('e')); }); document.dispatchEvent(new Event('zz4'));
  window.addEventListener('zz5', function () { show('window listener', new Error('e')); }); window.dispatchEvent(new Event('zz5'));
  setTimeout('show("timeout string", new Error("e"))', 1);
  const im = new Image(); im.onerror = function () { show('onerror prop', new Error('e')); }; im.dispatchEvent(new Event('error'));
  document.documentElement.setAttribute('onclick', 'show("attr handler", new Error("e"))'); document.documentElement.click();
  document.documentElement.setAttribute('onclick', '\n  show("attr handler 2", new Error("e"))'); document.documentElement.click();
  const s = document.createElement('script'); s.textContent = 'show("inserted inline", new Error("e"));\nfunction insfn() { return new Error("e"); }\nshow("inserted fn", insfn())'; document.documentElement.append(s);
  document.createElement('div').onclick = null;
  class CE extends HTMLElement { connectedCallback() { show('connectedCallback', new Error('e')); } constructor() { super(); show('ce ctor', new Error('e')); } } customElements.define('x-ce', CE); document.documentElement.append(document.createElement('x-ce'));
  new CE();
}
