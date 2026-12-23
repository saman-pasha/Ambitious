// react-app.js -- the app of react-app.html and react-hydrate.html, written without JSX (h is createElement)
(function () {
  'use strict';
  const h = React.createElement, { Component, Fragment, Suspense, createContext, forwardRef, lazy, memo, startTransition, useCallback, useContext, useDebugValue,
    useDeferredValue, useEffect, useId, useImperativeHandle, useInsertionEffect, useLayoutEffect, useMemo, useReducer, useRef, useState, useSyncExternalStore, useTransition } = React;
  const log = (...x) => console.log(...x);
  console.error = (e) => log('logged as an error: ' + (e && e.message || e));      // React's own report, without its stack
  const goods = [{ id: 1, name: 'Tea', price: 4.5, left: 12 }, { id: 2, name: 'Bread', price: 2.25, left: 2 }, { id: 3, name: 'Cheese & <jam>', price: 7, left: 5 }, { id: 4, name: 'Apples', price: 3.1, left: 40 }];

  // a store of its own, outside React
  const store = { lines: new Map([[2, 1]]), all: new Set(), snap: null,
    subscribe(f) { store.all.add(f); return () => store.all.delete(f); },
    get() { return store.snap || (store.snap = [...store.lines].map(([id, n]) => ({ id, n }))); },
    add(id, by) { const n = (store.lines.get(id) || 0) + by; if (n > 0) store.lines.set(id, n); else store.lines.delete(id); store.snap = null; for (const f of store.all) f(); } };
  const useCart = () => { const lines = useSyncExternalStore(store.subscribe, store.get, store.get); useDebugValue(lines.length); return lines; };
  const money = (x) => new Intl.NumberFormat('en-US', { style: 'currency', currency: 'EUR' }).format(x);

  const Theme = createContext('light'), Lang = createContext({ hello: 'Hello' });
  const Icon = ({ name, size = 16 }) => h('svg', { viewBox: '0 0 16 16', width: size, height: size, 'aria-hidden': true, strokeWidth: 2, className: 'icon ' + name },
    h('title', null, name), h('path', { d: name === 'plus' ? 'M8 2v12M2 8h12' : 'M2 8h12', stroke: 'currentColor', fillRule: 'evenodd' }));

  // what a class has: state, the life of a component, a snapshot before an update
  class Clock extends Component {
    constructor(props) { super(props); this.state = { ticks: 0 }; this.tick = this.tick.bind(this); }
    static getDerivedStateFromProps(props, state) { return state.name === props.name ? null : { name: props.name }; }
    componentDidMount() { log('Clock did mount'); this.timer = setInterval(this.tick, 20); }
    tick() { if (this.state.ticks === 3) clearInterval(this.timer); else this.setState((s) => ({ ticks: s.ticks + 1 }), () => log('ticked ' + this.state.ticks)); }
    shouldComponentUpdate(p, s) { return s.ticks !== this.state.ticks; }
    getSnapshotBeforeUpdate(p, s) { return s.ticks; }
    componentDidUpdate(p, s, snap) { if (snap === 2) log('Clock updated from ' + snap); }
    componentWillUnmount() { clearInterval(this.timer); log('Clock will unmount'); }
    render() { return h('p', { className: 'label' }, this.state.name, ' ticked ', this.state.ticks, ' times'); }
  }
  class Boundary extends Component {
    constructor(props) { super(props); this.state = { error: null }; }
    static getDerivedStateFromError(error) { return { error }; }
    componentDidCatch(error, info) { log('caught ' + error.message, typeof info.componentStack); }
    render() { return this.state.error ? h('p', { role: 'alert' }, 'Something went wrong: ', this.state.error.message) : this.props.children; }
  }
  const Broken = () => { throw new TypeError('no price'); };

  const Row = memo(function Row({ item, onAdd }) {
    return h('tr', { 'data-id': item.id }, h('td', null, item.name), h('td', { className: item.left < 3 ? 'low' : undefined }, money(item.price)),
      h('td', null, h('button', { id: 'add-' + item.id, type: 'button', title: 'Add ' + item.name, onClick: () => onAdd(item.id) }, h(Icon, { name: 'plus' }), ' Add')));
  });
  function Goods({ query }) {
    const late = useDeferredValue(query), add = useCallback((id) => { log('add ' + id); store.add(id, 1); }, []);
    const shown = useMemo(() => goods.filter((g) => g.name.toLowerCase().includes(late.toLowerCase())), [late]);
    return shown.length ? h('table', null, h('thead', null, h('tr', null, ['Name', 'Price', ''].map((x) => h('th', { key: x }, x)))), h('tbody', null, shown.map((g) => h(Row, { key: g.id, item: g, onAdd: add })))) : h('p', null, 'Nothing is called \u201c', late, '\u201d.');
  }
  function Cart() {
    const lines = useCart(), total = lines.reduce((t, l) => t + l.n * goods.find((g) => g.id === l.id).price, 0);
    useEffect(() => { document.title = `Shop (${lines.length})`; log('title set'); return () => log('title to change'); }, [lines]);
    return h('section', { 'aria-label': 'Cart' }, h('h2', null, 'Cart'), lines.length === 0 && h('p', null, 'It is empty.'),
      h('ul', null, lines.map(({ id, n }) => h('li', { key: id }, n, ' \u00d7 ', goods.find((g) => g.id === id).name, ' ', h('a', { href: '#less', id: 'less-' + id, onClick: (e) => { e.preventDefault(); store.add(id, -1); } }, 'less')))),
      h('p', null, 'Total: ', h('strong', null, money(total)), !!total && h(Fragment, null, h('br'), 'with ', lines.length, ' kinds')));
  }

  const Field = forwardRef(function Field({ label, ...rest }, ref) {
    const id = useId(), input = useRef(null);
    useImperativeHandle(ref, () => ({ focus: () => input.current.focus(), get text() { return input.current.value; } }), []);
    return h('p', null, h('label', { htmlFor: id }, label, ' '), h('input', { id, ref: input, ...rest }), h('span', { className: 'hidden' }, 'not shown'));
  });
  function reduce(state, a) {
    switch (a.type) {
      case 'type': return { ...state, text: a.text };
      case 'add': return state.text.trim() ? { text: '', next: state.next + 1, all: [...state.all, { id: state.next, text: state.text.trim(), done: false }] } : state;
      case 'toggle': return { ...state, all: state.all.map((t) => t.id === a.id ? { ...t, done: !t.done } : t) };
      case 'turn': return { ...state, all: [...state.all].reverse() };
      default: throw new Error('no such action');
    }
  }
  function Tasks({ first }) {
    const [state, send] = useReducer(reduce, first, (f) => ({ text: '', next: f.length, all: f.map((text, id) => ({ id, text, done: id === 1 })) }));
    const field = useRef(null);
    useEffect(() => { send({ type: 'type', text: '  milk ' }); send({ type: 'add' }); }, []);
    return h('form', { onSubmit: (e) => { e.preventDefault(); log('submit ' + field.current.text); send({ type: 'add' }); } }, h('h2', null, 'Tasks'),
      h(Field, { ref: field, label: 'New task', name: 'task', value: state.text, placeholder: 'What next?', onChange: (e) => send({ type: 'type', text: e.target.value }),
        onSelect: (e) => log('caret at ' + e.target.selectionStart + ' of ' + e.target.value.length), onKeyDown: (e) => { if (e.key === 'Escape') send({ type: 'type', text: '' }); } }),
      h('button', { id: 'add-task' }, 'Add'), h('button', { id: 'turn', type: 'button', onClick: () => send({ type: 'turn' }) }, 'Turn'),
      h('ol', null, state.all.map((t) => h('li', { key: t.id }, h('label', null, h('input', { type: 'checkbox', id: 'task-' + t.id, checked: t.done, onChange: () => send({ type: 'toggle', id: t.id }) }), ' ', t.done ? h('del', null, t.text) : t.text)))),
      h('p', null, state.all.filter((t) => !t.done).length, ' of ', state.all.length, ' left'));
  }
  const Late = lazy(() => new Promise((r) => setTimeout(() => r({ default: ({ who }) => h('p', null, 'A lazy part for ', who, '.') }), 30)));
  function Toast({ text }) { return ReactDOM.createPortal(h('div', { className: 'toast', role: 'status' }, text), document.getElementById('layer')); }
  function Measured() {
    const box = useRef(null), [size, set] = useState(null), order = useRef([]);
    useInsertionEffect(() => { order.current.push('insertion'); }, []);
    useLayoutEffect(() => { order.current.push('layout'); const b = box.current.getBoundingClientRect(); set(b.width + ' by ' + b.height); }, []);
    useEffect(() => { order.current.push('effect'); log('effects: ' + order.current.join(', ')); }, []);
    return h('div', { ref: box, style: { width: 120, height: 20, lineHeight: 1, marginTop: 4, WebkitLineClamp: 3, '--gap': '2px' } }, 'Box of ', size);
  }
  function Search({ query, set }) {
    const [busy, start] = useTransition(), [text, type] = useState(query), [kind, pick] = useState('all'), hello = useContext(Lang).hello, theme = useContext(Theme);
    return h('div', { className: 'row ' + theme, onClickCapture: () => log('row captured'), onClick: (e) => log('row clicked by ' + e.target.tagName) },
      h('input', { id: 'q', 'aria-label': 'Search', value: text, onChange: (e) => { const v = e.target.value; log('search ' + v); type(v); start(() => set(v)); } }),
      h('select', { id: 'kind', value: kind, onChange: (e) => pick(e.target.value) }, h('option', { value: 'all' }, 'All'), h('option', { value: 'food' }, 'Food')),
      h('textarea', { id: 'note', defaultValue: 'a note', rows: 2 }), h('button', { id: 'clear', onClick: (e) => { e.stopPropagation(); log('cleared'); set('cheese'); type('cheese'); pick('food'); } }, 'Only cheese'),
      h('span', { className: 'grow' }, hello, busy ? '...' : '!', ' Kind: ', kind));
  }
  function App({ first }) {
    const [query, set] = useState(''), [open, setOpen] = useState(false), [part, setPart] = useState(false);
    useEffect(() => { startTransition(() => setPart(true)); }, []);
    return h(Theme.Provider, { value: 'dark' }, h(Lang.Provider, { value: { hello: 'Welcome' } },
      h('header', null, h('h1', null, 'The shop'), h('nav', null, h('a', { href: '/' }, 'Home'), ' ', h('a', { href: '/help', target: '_blank', rel: 'noreferrer' }, 'Help'))),
      h(Search, { query, set }), h(Goods, { query }), h(Cart), h(Tasks, { first }),
      h('p', { dangerouslySetInnerHTML: { __html: 'Prices are <b>without</b> warranty &amp; <i>in euros</i>.' } }),
      part && h(Boundary, null, h(Broken)), part && h(Suspense, { fallback: h('p', null, 'Loading a part...') }, h(Late, { who: 'you' })), h(Measured),
      h('button', { id: 'open', onClick: () => setOpen((o) => !o) }, open ? 'Close' : 'Open'), open && h('div', null, h(Clock, { name: 'clock', key: 'c' }), h(Toast, { text: 'Opened ' + [1, 2, 3].join('-') })),
      null, false, undefined, true, 0, '', [h('hr', { key: 'a' }), h('small', { key: 'b' }, 'End')]));
  }
  const root = document.getElementById('root'), app = h(App, { first: ['wash', 'cook'] });
  if (root.hasAttribute('data-server')) {
    const was = root.querySelector('h1');
    ReactDOM.hydrateRoot(root, app, { onRecoverableError: (e) => log('recovered from ' + e.message) });
    setTimeout(() => log('hydrated: the same heading ' + (was === root.querySelector('h1'))), 300);
  } else if (window.ReactDOMServer) window.ShopApp = app;
  else ReactDOM.createRoot(root).render(app);
})();
