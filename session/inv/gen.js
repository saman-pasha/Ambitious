// gen.js -- a page that makes one of each common object, and prints every member name of its chain (Chromium's side); then a page that
// asks for exactly these names with `in` (either side): what Ambitious lacks is what the second page prints there
const fs = require('fs');
const make = `
const tags = 'a abbr area article audio b base blockquote body br button canvas caption col data datalist del details dialog div dl embed fieldset font form frameset h1 head hr html iframe img input ins label legend li link map marquee menu meta meter object ol optgroup option output p param picture pre progress q script select slot source span style table tbody td template textarea time title tr track ul video'.split(' ');
const svgs = 'svg g path rect circle ellipse line polyline polygon text tspan textPath use image defs symbol marker mask clipPath pattern linearGradient radialGradient stop filter feBlend title desc a style script foreignObject animate'.split(' ');
const O = [];
const M = [['window', () => window], ['document', () => document], ['location', () => location], ['history', () => history], ['navigator', () => navigator], ['screen', () => screen], ['performance', () => performance],
  ['text', () => document.createTextNode('x')], ['comment', () => document.createComment('x')], ['attr', () => { const d = document.createElement('div'); d.setAttribute('q', '1'); return d.attributes[0]; }]];
for (const t of tags) M.push(['<' + t + '>', () => document.createElement(t)]);
for (const t of svgs) M.push(['svg:' + t, () => document.createElementNS('http://www.w3.org/2000/svg', t)]);
M.push(['mathml', () => document.createElementNS('http://www.w3.org/1998/Math/MathML', 'mi')]);
for (const [n, f] of [...M, ['Event', () => new Event('x')], ['CustomEvent', () => new CustomEvent('x')], ['UIEvent', () => new UIEvent('x')], ['MouseEvent', () => new MouseEvent('x')], ['PointerEvent', () => new PointerEvent('x')], ['KeyboardEvent', () => new KeyboardEvent('x')], ['InputEvent', () => new InputEvent('x')], ['FocusEvent', () => new FocusEvent('x')], ['SubmitEvent', () => new SubmitEvent('submit')], ['MessageEvent', () => new MessageEvent('x')], ['ProgressEvent', () => new ProgressEvent('x')], ['PopStateEvent', () => new PopStateEvent('x')], ['HashChangeEvent', () => new HashChangeEvent('x')], ['StorageEvent', () => new StorageEvent('x')],
  ['style', () => document.body.style], ['computed', () => getComputedStyle(document.body)], ['classList', () => document.body.classList], ['dataset', () => document.body.dataset], ['children', () => document.body.children], ['childNodes', () => document.body.childNodes], ['attributes', () => document.body.attributes], ['rect', () => document.body.getBoundingClientRect()], ['rects', () => document.body.getClientRects()],
  ['localStorage', () => localStorage], ['matchMedia', () => matchMedia('all')], ['XMLHttpRequest', () => new XMLHttpRequest()], ['Headers', () => new Headers()], ['Request', () => new Request('https://a.test/')], ['Response', () => new Response('')], ['FormData', () => new FormData()], ['MutationObserver', () => new MutationObserver(() => 0)], ['customElements', () => customElements], ['shadowRoot', () => document.createElement('div').attachShadow({ mode: 'open' })], ['implementation', () => document.implementation], ['doctype', () => document.doctype],
  ['TextEncoder', () => new TextEncoder()], ['TextDecoder', () => new TextDecoder()], ['styleSheet', () => new CSSStyleSheet()], ['validity', () => document.createElement('input').validity], ['Error', () => new Error('x')]]) { try { const o = f(); if (o === undefined || o === null) O.push([n, null, 'is ' + o]); else O.push([n, o]); } catch (e) { O.push([n, null, String(e)]); } }
`;
fs.writeFileSync('names.html', `<!DOCTYPE html><title>names</title><body><script>${make}
const names = (o) => { const r = new Set(); for (; o && o !== Object.prototype; o = Object.getPrototypeOf(o)) for (const k of Object.getOwnPropertyNames(o)) if (!/^\\d+$/.test(k)) r.add(k); return [...r]; };
console.log('JSON' + JSON.stringify(O.map(([n, o]) => [n, o ? names(o) : []])));
</script></body>`);
fs.writeFileSync('make.txt', make);
