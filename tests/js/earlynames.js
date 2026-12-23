// V8's early errors for names: await and arguments in static blocks and fields, escapes, directives; what an eval's code may hold
const t = (s, how) => { let r; try { r = how ? how(s) : (0, eval)(s); r = 'fine'; } catch (e) { r = e.constructor.name + ': ' + e.message; } console.log(JSON.stringify(s) + ' => ' + r); };
for (const s of [
  'class C { static { await; } }', 'class C { static { var await; } }', 'class C { static { let await; } }', 'class C { static { const await = 1; } }', 'class C { static { class await { } } }',
  'class C { static { (class await { }); } }', 'class C { static { function await() { } } }', 'class C { static { (function await() { }); } }', 'class C { static { (function await(await) { }); } }',
  'class C { static { (function (await) { }); } }', 'class C { static { (function () { await; }); } }', 'class C { static { (function () { var await; }); } }', 'class C { static { (await) => 1; } }', 'class C { static { await => 1; } }', 'class C { static { (x = await) => 1; } }',
  'class C { static { x => await; } }', 'class C { static { () => { await; } } }', 'class C { static { () => { var await; } } }', 'class C { static { ({ await }); } }', 'class C { static { ({ await: 1 }); } }', 'class C { static { ({ await() { } }); } }', 'class C { static { ({ await } = {}); } }',
  'class C { static { ({ x: await } = {}); } }', 'class C { static { var { await } = {}; } }', 'class C { static { var { x: await } = {}; } }', 'class C { static { var [await] = []; } }', 'class C { static { [await] = []; } }', 'class C { static { try { } catch (await) { } } }', 'class C { static { await: 1; } }', 'class C { static { break await; } }',
  'class C { static { for (await of []); } }', 'class C { static { for (var await of []); } }', 'class C { static { async function f() { await 1; } } }', 'class C { static { (async () => { await 1; }); } }', 'class C { static { (async () => { await; }); } }', 'class C { static { await 1; } }', 'class C { static { class D { [await]; } } }', 'class C { static { class D { x = await; } } }', 'class C { static { class D { static { await; } } } }', 'class C { static { class D { [await] = 1 } } }', 'class C { static { class D extends await { } } }',
  'class C { static { (class { await() { } }); } }', 'class C { static { (class { x = await }); } }', 'class C { static { (function* () { await; }); } }', 'class C { static { (function* await() { }); } }', 'class C { static { await.x; } }', 'class C { static { x.await; } }', 'class C { static { arguments; } }', 'class C { static { () => arguments; } }', 'class C { static { (function () { arguments; }); } }', 'class C { static { var arguments; } }', 'class C { static { ({ arguments }); } }', 'class C { static { yield; } }', 'class C { static { return; } }',
  '(async function await() { })', 'async function await() { }', '(async function* await() { })', 'async function* await() { }', '(async function eval() { "use strict"; })', '"use strict"; (async function eval() { })', '"use strict"; (async function arguments() { })', '"use strict"; (async function* eval() { })', '"use strict"; (async function* arguments() { })', '"use strict"; (function* eval() { })', '"use strict"; (function eval() { })', '"use strict"; async function eval() { }', '"use strict"; async function* arguments() { }', '"use strict"; (async function* yield() { })', '(async function* yield() { })', '(function* yield() { })', 'async function* yield() { }', '(async function yield() { })', '"use strict"; (async function yield() { })', '(function await() { })', '(function* await() { })',
  'class C { m(...r) { "use strict"; } }', 'class C { m({ a }) { "use strict"; } }', 'class C { m(a = 1) { "use strict"; } }', 'class C { m(a) { "use strict"; } }', 'class C { static m([a]) { "use strict"; } }', 'class C { *m(...r) { "use strict"; } }', 'class C { async m(...r) { "use strict"; } }', 'class C { async *m(...r) { "use strict"; } }', 'class C { constructor(...r) { "use strict"; } }', 'class C { set m({ a }) { "use strict"; } }', '"use strict"; function f(...r) { "use strict"; }', '"use strict"; (...r) => { "use strict"; }', '"use strict"; ({ m(a = 1) { "use strict"; } })', '"use strict"; function f(a) { "use strict"; }', 'function f() { "use strict"; return (a = 1) => { "use strict"; }; }',
  'function f() { eval("super.x"); }', 'n\\u0065w Date', '({ g\\u0065t x() { } })', '({ \\u0061sync m() { } })', 'class C { st\\u0061tic m() { } }', 'class C { st\\u0061tic { } }', '(\\u0061sync () => 1)', '\\u0061sync function f() { }', 'for (x \\u006ff []);', 'new.t\\u0061rget', '(function () { new.t\\u0061rget })', 'l\\u0065t x = 1;', 'l\\u0065t\nx = 1;', '"use strict"; l\\u0065t x = 1;', 'v\\u0061r x', '({ v\\u0061r: 1 })', 'x.v\\u0061r', 'function* g() { yi\\u0065ld 1; }', 'async function f() { aw\\u0061it 1; }', 'tru\\u0065', 'typ\\u0065of 1', '1 \\u0069n {}', '1 inst\\u0061nceof Object',
]) t(s);
t('eval("super()")', (s) => Function(s)());
t('super in evals', () => { const o = { m() { return eval('super.toString').name; } }; return o.m(); });
const e = (name, f) => { let r; try { r = f(); r = typeof r === 'function' ? 'function ' + r.name : String(r); } catch (e) { r = e.constructor.name + ': ' + e.message; } console.log(name + ': ' + r); };
class B { constructor() { this.b = 1; } get g() { return 'B.g'; } static s() { return 'B.s'; } }
e('eval super() in a derived constructor', () => { class D extends B { constructor() { eval('super()'); } } return new D().b; });
e('eval super() in its arrow', () => { class D extends B { constructor() { (() => eval('super()'))(); } } return new D().b; });
e('eval of eval of super()', () => { class D extends B { constructor() { eval("eval('super()')"); } } return new D().b; });
e('eval of arrow of super()', () => { class D extends B { constructor() { eval('(() => super())()'); } } return new D().b; });
e('eval super() in a base constructor', () => { class D { constructor() { eval('super()'); } } return new D().b; });
e('eval super() in a method', () => { class D extends B { m() { return eval('super()'); } } return new D().m(); });
e('eval super() in a function', () => { function f() { return eval('super()'); } return f(); });
e('eval super() in a function in a constructor', () => { class D extends B { constructor() { super(); (function () { eval('super()'); })(); } } return new D().b; });
e('eval super() in a field', () => { class D extends B { x = eval('super()'); } return new D().x; });
e('eval super() in a field\'s arrow', () => { class D extends B { x = () => eval('super()'); } return new D().x(); });
e('eval super() in a static block', () => { class D extends B { static { eval('super()'); } } return 1; });
e('indirect eval super()', () => { class D extends B { constructor() { (0, eval)('super()'); } } return new D().b; });
e('eval super.x in a method', () => { class D extends B { m() { return eval('super.g'); } } return new D().m(); });
e('eval super.x in its arrow', () => { class D extends B { m() { return (() => eval('super.g'))(); } } return new D().m(); });
e('eval super.x in a static', () => { class D extends B { static m() { return eval('super.s()'); } } return D.m(); });
e('eval super.x in a field', () => { class D extends B { x = eval('super.g'); } return new D().x; });
e('eval super.x in a static field', () => { class D extends B { static x = eval('super.s()'); } return D.x; });
e('eval super.x in a static block', () => { let r; class D extends B { static { r = eval('super.s()'); } } return r; });
e('eval super.x in an object\'s method', () => ({ m() { return eval('super.toString').name; } }).m());
e('eval super.x in a getter', () => ({ get m() { return eval('super.toString').name; } }).m);
e('eval super.x in an object\'s function', () => ({ m: function () { return eval('super.toString').name; } }).m());
e('eval super.x in a function', () => { function f() { return eval('super.x'); } return f(); });
e('eval super.x in a function in a method', () => { class D extends B { m() { return (function () { return eval('super.g'); })(); } } return new D().m(); });
e('eval super.x nowhere', () => (0, eval)('super.x'));
e('eval super.x in an arrow of a script', () => (0, eval)('(() => eval("super.x"))()'));
e('eval new.target in a function', () => { function f() { return eval('new.target'); } return f(); });
e('eval new.target constructed', () => { let r; function f() { r = eval('new.target') === f; } new f(); return r; });
e('eval new.target in an arrow of a script', () => (0, eval)('(() => eval("new.target"))()'));
e('eval new.target in an arrow of a function', () => { function f() { return (() => eval('new.target'))(); } return f(); });
e('eval new.target nowhere', () => (0, eval)('new.target'));
e('eval new.target in a field', () => { class D { x = eval('new.target'); } return new D().x; });
e('Function new.target', () => Function('return eval("new.target")')());
e('Function super.x', () => Function('return eval("super.x")')());
e('eval arguments in a field', () => { class D { x = eval('arguments'); } return new D().x; });
e('eval arguments in a field\'s arrow', () => { class D { x = () => eval('arguments'); } return new D().x(); });
e('eval arguments in a field\'s function', () => { class D { x = function () { return eval('arguments.length'); }; } return new D().x(1, 2); });
e('eval arguments in a static block', () => { class D { static { eval('arguments'); } } return 1; });
e('eval a function with arguments in a field', () => { class D { x = eval('(function () { return arguments.length; })')(1); } return new D().x; });
e('eval an arrow with arguments in a field', () => { class D { x = eval('(() => arguments)'); } return new D().x; });
e('eval of eval of arguments in a field', () => { class D { x = eval('eval("arguments")'); } return new D().x; });
e('eval typeof arguments in a field', () => { class D { x = eval('typeof arguments'); } return new D().x; });
e('eval arguments in a computed name', () => { return (function () { class D { [eval('arguments[0]')] = 1; } return Object.keys(new D()).join(); })('k'); });
e('indirect eval arguments in a field', () => { class D { x = (0, eval)('typeof arguments'); } return new D().x; });
e('eval var arguments in a field', () => { class D { x = eval('var arguments = 1; 2'); } return new D().x; });
e('await in an eval in a static block', () => { class D { static { eval('var await = 1'); } } return 1; });
e('await in an indirect eval in a static block', () => { class D { static { (0, eval)('var await = 1'); } } return 1; });
