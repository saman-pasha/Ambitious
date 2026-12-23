// an error's stack: its header, when it is made, what a script may set, captureStackTrace's objects
const show = (l, v) => console.log(l + ': ' + v);
const h = (e) => String(e.stack).split('\n    at')[0];
{
  const e = new Error('first'); const s0 = h(e); e.message = 'second'; e.name = 'N'; show('read first, then changed', s0 + ' | ' + h(e));
}
{ const e = new Error('first'); e.message = 'second'; show('msg changed', h(e)); }
{ const e = new Error('first'); e.name = 'N'; show('name changed', h(e)); }
{ const e = new Error('first'); delete e.message; show('msg deleted', h(e)); }
{ const e = new Error(); e.message = 'later'; show('msg added', h(e)); }
{ const e = new Error(); e.name = 'later'; show('name added', h(e)); }
{ const e = new Error('m'); Object.setPrototypeOf(e, TypeError.prototype); show('proto changed', h(e)); }
{ const e = new Error('m'); Object.setPrototypeOf(e, null); show('proto null', h({ get stack() { return Object.getOwnPropertyDescriptor(e, 'stack').get.call(e); } })); }
{ const e = new Error('m'); Object.defineProperty(e, 'message', { get() { return 'getter'; } }); show('msg getter', h(e)); }
{ const e = new Error('m'); Object.defineProperty(e, 'name', { get() { return 'getter'; } }); show('name getter', h(e)); }
{ const e = new Error('m'); Object.defineProperty(e, 'name', { get() { throw new TypeError('inner'); } }); try { show('name getter throws', h(e)); } catch (x) { show('threw', x.message); } }
{ const e = new Error('m'); e.toString = () => 'TS'; show('toString own', h(e)); }
{ const p = Error.prototype.toString; Error.prototype.toString = () => 'PTS'; show('toString proto', h(new Error('m'))); Error.prototype.toString = p; }
{ class M extends Error { constructor(m) { super(m); this.message = 'set ' + m; this.name = 'M'; } } show('class set message', h(new M('a'))); }
{ class M extends Error { constructor(m) { super(); this.message = 'set ' + m; this.name = 'M'; } } show('class set message, none to super', h(new M('a'))); }
{ function M(m) { this.message = m; this.name = 'Old'; Error.captureStackTrace(this, M); } M.prototype = Object.create(Error.prototype); M.prototype.constructor = M; const e = new M('q'); show('old style', h(e)); e.message = 'z'; show('old style after', h(e)); }
{ function M(m) { Error.captureStackTrace(this, M); this.message = m; this.name = 'Old';  } M.prototype = Object.create(Error.prototype); M.prototype.constructor = M; const e = new M('q'); show('old style, capture first', h(e)); }
{ const o = {}; Error.captureStackTrace(o); show('plain obj', h(o)); }
{ const o = { name: 'N', message: 'M' }; Error.captureStackTrace(o); o.message = 'M2'; show('plain obj with name', h(o)); }
{ const o = { toString() { return 'TS'; } }; Error.captureStackTrace(o); show('plain obj toString', h(o)); }
{ const o = []; Error.captureStackTrace(o); show('array', h(o)); }
{ const o = function f() {}; Error.captureStackTrace(o); show('function', h(o)); }
{ const o = Object.create(null); Error.captureStackTrace(o); show('null proto', h(o)); }
{ const e = new Error('m'); const d = Object.getOwnPropertyDescriptor(e, 'stack'); const d2 = Object.getOwnPropertyDescriptor(new Error('n'), 'stack'); show('same getter', (d.get === d2.get) + ' ' + (d.set === d2.set)); show('getter on other', typeof d.get.call({}) + ' ' + typeof d.get.call(d2) + ' ' + h({ stack: d.get.call(Object.create(e)) })); }
{ const e = new Error('m'); e.stack = 'mine'; const d = Object.getOwnPropertyDescriptor(e, 'stack'); show('set', e.stack + ' ' + Object.keys(d).join()); e.stack = 5; show('set 5', e.stack); }
{ const e = new Error('m'); const c = Object.create(e); c.stack = 'child'; show('set on child', c.stack + ' own ' + Object.hasOwn(c, 'stack') + ' ' + h(e)); }
{ const o = {}; Error.captureStackTrace(o); const d = Object.getOwnPropertyDescriptor(o, 'stack'); show('cst desc', Object.keys(d).join() + ' ' + d.enumerable + ' ' + d.configurable + ' ' + d.writable); o.stack = 3; show('cst set', o.stack); show('names', Object.getOwnPropertyNames(o)); }
{ const e = new Error('m'); Object.freeze(e); show('frozen', h(e)); try { 'use strict'; e.stack = 4; show('frozen set', h(e)); } catch (x) { show('frozen set threw', x.message); } }
{ const e = Object.freeze({}); try { Error.captureStackTrace(e); show('frozen cst', typeof e.stack); } catch (x) { show('frozen cst threw', x.name + ': ' + x.message); } }
{ const e = Object.preventExtensions({}); try { Error.captureStackTrace(e); show('nonext cst', typeof e.stack); } catch (x) { show('nonext cst threw', x.name + ': ' + x.message); } }
for (const v of [undefined, null, 1, 'x', Symbol('s')]) { try { Error.captureStackTrace(v); show('cst of', String(v)); } catch (x) { show('cst threw', x.name + ': ' + x.message); } }
{ const e = new Error('m'); Error.captureStackTrace(e); show('cst on error', Reflect.ownKeys(e).join() + ' ' + h(e)); }
{ const o = { stack: 5 }; Error.captureStackTrace(o); show('cst over data', Reflect.ownKeys(o).join() + ' ' + h(o) + ' ' + Object.keys(Object.getOwnPropertyDescriptor(o, 'stack'))); }
{ show('Error() no new', h(Error('m')) + ' ' + Reflect.ownKeys(Error('m')).join()); }
{ const d = Object.getOwnPropertyDescriptor(new Error('q'), 'stack'); try { show('setter on obj', d.set.call({}, 5)); const o = {}; d.set.call(o, 5); show('  keys', Reflect.ownKeys(o).join()); } catch (x) { show('setter threw', x.message); } try { d.set.call(1, 5); show('setter on 1', 'ok'); } catch (x) { show('setter 1 threw', x.message); } try { show('getter on 1', d.get.call(1)); } catch (x) { show('getter 1 threw', x.message); } try { show('getter on undefined', d.get.call(undefined)); } catch (x) { show('getter threw', x.message); } }
