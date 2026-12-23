// tools/bench/ask.js -- each member Ambitious has (tests/ambitious.idl), asked in Chromium (Playwright's headless
// shell) and in Ambitious what it answers when it is used wrongly, and what becomes of the values written to it:
//
//   node tools/bench/ask.js [NAME...]     the answers that differ, of the interfaces named, or of all; their number last
//   node tools/bench/ask.js -p [NAME...]  the page itself
//
// An attribute's getter and setter: name, length, source text; called on another object, on null, with new. A method:
// the same, and on an object of its interface: no argument, one, as many symbols as it needs, as many objects. An
// attribute that can be set: each of 17 values written to a new object, read back, with the element's attributes as
// they are then. An interface no line of MADE makes an object of is asked the first part alone: add its line. The
// functions of an interface object ('static Response') are asked as its methods are.
// What only the page's clock, address or size gives is left out (SKIP), and so is what would leave the page.
const fs = require('fs');
const os = require('os');
const path = require('path');
const root = path.resolve(__dirname, '../..');

const PAGE = `<!DOCTYPE html><title>ask</title><body><div id=d class="a b" style="color:red"><p>x</p></div><form id=f><input id=i name=n><select id=s><option>1</select><button id=b>b</button></form><style>p { color: red }</style>
<script>
(function () {
var OURS = MEMBERS;
function $(x) { return document.getElementById(x); }
function el(t) { return function () { return document.createElement(t); }; }
function sheet() { var s = document.styleSheets[0]; if (!s.cssRules.length) s.insertRule('p { color: red }'); return s; }
function rule() { return sheet().cssRules[0]; }
var TAGS = { Anchor: 'a', DList: 'dl', Directory: 'dir', FieldSet: 'fieldset', Heading: 'h1', IFrame: 'iframe', Image: 'img', Media: 'video', Mod: 'ins', OList: 'ol', OptGroup: 'optgroup', Paragraph: 'p', Quote: 'blockquote',
  TableCaption: 'caption', TableCell: 'td', TableCol: 'col', TableRow: 'tr', TableSection: 'tbody', TextArea: 'textarea', UList: 'ul', DataList: 'datalist', FrameSet: 'frameset' };
var MADE = {
  Node: el('div'), Element: el('div'), HTMLElement: el('div'), Document: function () { return document; }, CharacterData: function () { return document.createTextNode('abc'); }, Text: function () { return document.createTextNode('abc'); },
  SVGElement: function () { var d = document.createElement('div'); d.innerHTML = '<svg></svg>'; return d.firstChild; }, EventTarget: function () { return new EventTarget(); }, NodeList: function () { return document.querySelectorAll('p'); },
  HTMLCollection: function () { return document.getElementsByTagName('p'); }, DOMTokenList: function () { return document.createElement('div').classList; }, DOMStringMap: function () { return document.createElement('div').dataset; },
  ShadowRoot: function () { return document.createElement('div').attachShadow({ mode: 'open' }); }, CustomElementRegistry: function () { return customElements; }, MutationObserver: function () { return new MutationObserver(function () {}); },
  CSSStyleDeclaration: function () { return document.createElement('div').style; }, StyleSheet: sheet, CSSStyleSheet: sheet, StyleSheetList: function () { return document.styleSheets; }, MediaList: function () { return sheet().media; },
  CSSRuleList: function () { return sheet().cssRules; }, CSSRule: rule, CSSStyleRule: rule, DOMRectReadOnly: function () { return $('d').getBoundingClientRect(); }, DOMRect: function () { return $('d').getBoundingClientRect(); },
  DOMRectList: function () { return $('d').getClientRects(); }, ValidityState: function () { return $('i').validity; }, FormData: function () { return new FormData(); }, Headers: function () { return new Headers(); },
  Request: function () { return new Request('https://e.test/'); }, Response: function () { return new Response('x'); }, XMLHttpRequest: function () { return new XMLHttpRequest(); }, XMLHttpRequestUpload: function () { return new XMLHttpRequest().upload; }, Storage: function () { return sessionStorage; },
  History: function () { return history; }, Navigator: function () { return navigator; }, Screen: function () { return screen; }, MediaQueryList: function () { return matchMedia('(min-width: 1px)'); }, window: function () { return window; },
  AbortController: function () { return new AbortController(); }, AbortSignal: function () { return new AbortController().signal; }, DOMException: function () { return new DOMException('m', 'AbortError'); }, QuotaExceededError: function () { return new QuotaExceededError('m'); },
  URL: function () { return new URL('https://u:p@e.test:8080/a/b?q=1#h'); }, URLSearchParams: function () { return new URLSearchParams('a=1&b=2'); }, Attr: function () { var e = document.createElement('p'); e.id = 'i'; return e.attributes[0]; },
  NamedNodeMap: function () { var e = document.createElement('p'); e.id = 'i'; return e.attributes; }, DocumentFragment: function () { return document.createDocumentFragment(); }, Selection: function () { return getSelection(); },
  TreeWalker: function () { return document.createTreeWalker($('d')); }, NodeIterator: function () { return document.createNodeIterator($('d')); },
  IntersectionObserver: function () { return new IntersectionObserver(function () {}); }, ResizeObserver: function () { return new ResizeObserver(function () {}); },
  ReadableStream: function () { return new ReadableStream(); }, ReadableStreamDefaultReader: function () { return new ReadableStream().getReader(); }, WritableStream: function () { return new WritableStream(); },
  WritableStreamDefaultWriter: function () { return new WritableStream().getWriter(); }, TransformStream: function () { return new TransformStream(); }, TextDecoderStream: function () { return new TextDecoderStream(); },
  TextEncoderStream: function () { return new TextEncoderStream(); }, CountQueuingStrategy: function () { return new CountQueuingStrategy({ highWaterMark: 1 }); }, ByteLengthQueuingStrategy: function () { return new ByteLengthQueuingStrategy({ highWaterMark: 1 }); }
};
['Event', 'CustomEvent', 'UIEvent', 'MouseEvent', 'KeyboardEvent', 'InputEvent', 'FocusEvent', 'SubmitEvent', 'ProgressEvent'].forEach(function (n) { MADE[n] = function () { return new window[n]('x'); }; });
var SKIP = /^(location|cookie|designMode|domain|submit|requestSubmit|reload|assign|replace|write|writeln|open|close|print|alert|prompt|confirm|stop|back|forward|go|outerHTML|outerText|name|opener|status|fetch|length|self|parent|frames|top|performance|screen(X|Y|Left|Top)?|(inner|outer)(Width|Height)|page[XY]Offset|scroll[XY]|devicePixelRatio)$/;
var VALUES = ['x', '', ' 7 ', 5, 0, -1, 1.5, 4294967295, NaN, true, false, null, undefined, 'https://e.test/a?b#c', 'TRUE', 'until-found', { toString: function () { return 'obj'; } }];
function object(n) {
  if (/^static /.test(n)) return function () { return window[n.slice(7)]; };
  var m = /^HTML(\\w+)Element$/.exec(n);
  if (!MADE[n] && m) { var o = document.createElement(TAGS[m[1]] || m[1].toLowerCase()); if (o.constructor.name === n || n === 'HTMLMediaElement') return el(o.localName); }
  return MADE[n];
}
function show(v) {
  if (v instanceof Promise) { v.catch(function () {}); return 'a promise'; }
  if (typeof v === 'string') return JSON.stringify(v);
  if (!v || typeof v !== 'object') return String(v);
  return Object.prototype.toString.call(v) + (v instanceof CSSStyleDeclaration ? v.cssText : v instanceof DOMTokenList ? v.value : v instanceof MediaList ? v.mediaText : '');
}
function kind(v) { var s = show(v); return typeof v === 'object' && v ? s : typeof v; }
function T(f, how) { try { return how(f()); } catch (e) { return e.name + ': ' + e.message; } }
function filled(n, v) { var a = []; while (a.length < n) a.push(typeof v === 'function' ? v() : v); return a; }
var out = [];
function say(n, k, l) { l.forEach(function (x) { out.push(n + '.' + k + ' ' + x[0] + ': ' + x[1]); }); }
function wrong(d, f, what) {
  return [[what, f.name + ' ' + f.length + ' ' + String(f) + ' ' + ('prototype' in f)], [what + ' on {}', T(function () { return f.call({}, 1); }, kind)], [what + ' on null', T(function () { return f.call(null, 1); }, kind)], [what + ' with new', T(function () { return new f(); }, kind)]];
}
Object.keys(OURS).forEach(function (n) {
  var P = n === 'window' ? window : /^static /.test(n) ? window[n.slice(7)] : window[n] && window[n].prototype, make = object(n);
  if (!P) return;
  OURS[n].forEach(function (k) { try { ask(n, k, P, make); } catch (e) { say(n, k, [['asked', 'the page stopped: ' + e]]); } });
});
function ask(n, k, P, make) {
    var d = Object.getOwnPropertyDescriptor(P, k), own = n === 'window';
    if (!d || SKIP.test(k)) return;
    if (own && (/^[A-Z]|^webkit[A-Z]/.test(k) || d.value && typeof d.value !== 'function')) return;
    if (d.get) say(n, k, wrong(d, d.get, 'read'));
    if (d.set) say(n, k, wrong(d, d.set, 'written'));
    var f = d.value;
    if (typeof f === 'function') {
      say(n, k, own ? [['called', f.name + ' ' + f.length + ' ' + String(f)], ['called with new', T(function () { return new f(); }, kind)]] : wrong(d, f, 'called'));
      if (!make) return;
      var o = make();
      if (n !== 'Document' || k !== 'replaceChildren') say(n, k, [['with nothing', T(function () { return f.call(o); }, kind)]]);
      if (f.length > 1) say(n, k, [['with one', T(function () { return f.call(o, 'a'); }, kind)]]);
      if (f.length) say(n, k, [['with symbols', T(function () { return f.apply(o, filled(f.length, function () { return Symbol('q'); })); }, kind)], ['with objects', T(function () { return f.apply(o, filled(f.length, function () { return {}; })); }, kind)]]);
    } else if (d.set && make && !own && !/^on/.test(k) && !(n === 'Document' && k === 'body')) {
      say(n, k, [['= a symbol', T(function () { make()[k] = Symbol('q'); }, kind)]]);
      VALUES.forEach(function (v) {
        var o = make(), s = T(function () { o[k] = v; return o[k]; }, show);
        if (o instanceof Element) s += ' <' + o.getAttributeNames().map(function (q) { return q + '=' + JSON.stringify(o.getAttribute(q)); }).join(' ') + '>';
        say(n, k, [['= ' + (typeof v === 'object' && v ? 'an object' : typeof v === 'string' ? JSON.stringify(v) : String(v)), s]]);
      });
    }
}
out.forEach(function (l) { console.log('ask ' + l.replace(/\\n/g, '\\\\n')); });
})();
</script>`;

// the members of tests/ambitious.idl, an interface at a time
function ours(only) {
  const m = {};
  for (const l of fs.readFileSync(path.join(root, 'tests/ambitious.idl'), 'utf8').split('\n')) {
    const p = l.split('|').map((x) => x.trim()), n = p[0].split(' : ')[0];
    if (p.length < 4 || /^own |^namespace /.test(n) || (only.length && !only.includes(n))) continue;
    const names = (l) => l.split(' ').filter((x) => x && !x.startsWith('@@')).map((x) => x.replace(/[=(:{].*$/, ''));
    m[n] = names(p[3]);
    if (p[2]) m['static ' + n] = names(p[2]);
  }
  return m;
}
const answers = (lines) => new Map(lines.filter((l) => l.startsWith('ask ')).map((l) => { const i = l.indexOf(': '); return [l.slice(4, i), l.slice(i + 2)]; }));

(async () => {
  const args = process.argv.slice(2), text = PAGE.replace('MEMBERS', () => JSON.stringify(ours(args.filter((a) => a !== '-p'))));
  if (args[0] === '-p') return process.stdout.write(text + '\n');
  const f = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'amb-ask.')), 'ask.html');
  fs.writeFileSync(f, text);
  const { chromium } = require('playwright');
  const browser = await chromium.launch(), page = await browser.newPage({ viewport: { width: 800, height: 600 } }), lines = [];
  page.on('console', (m) => lines.push(m.text()));
  await page.goto('file://' + f, { waitUntil: 'load' });
  await browser.close();
  const them = answers(lines);
  const us = answers(require('child_process').execFileSync('sh', [path.join(root, 'bin/ambitious'), 'script', f], { encoding: 'utf8', maxBuffer: 1 << 28 }).split('\n').map((l) => l.replace(/^console [a-z]* *\[\d*\] /, '')));
  let n = 0;
  for (const [k, v] of them) if (us.get(k) !== v) { n++; console.log(`${k}\n    ${v}\n    ${us.has(k) ? us.get(k) : 'no answer'}`); }
  console.log(`-- ${n} of ${them.size} answers differ (Chromium's first)`);
})();
