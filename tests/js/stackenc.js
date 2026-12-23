// the places of the functions the call sites are in
Error.prepareStackTrace = (e, s) => s;
const p = (l, s) => console.log(l, s.getEnclosingLineNumber(), s.getEnclosingColumnNumber(), s.getPosition(), s.getLineNumber(), s.getColumnNumber());
p('Function', new Function('return new Error("m").stack')()[0]);
p('Function2', new Function('a', 'b', 'return new Error("m").stack')()[0]);
p('GF', new (Object.getPrototypeOf(function* () { }).constructor)('yield new Error("m").stack')().next().value[0]);
new (Object.getPrototypeOf(async function () { }).constructor)('return new Error("m").stack')().then((s) => p('AF', s[0]));
p('eval fn', eval('(function () { return new Error("m").stack; })()')[0]);
p('eval fn', (0, eval)('  (function f() { return new Error("m").stack; })()')[0]);
class C { constructor() { this.s = new Error('m').stack; } }
p('C', new C().s[0]);
class D { constructor () { this.s = new Error('m').stack; } }
p('D', new D().s[0]);
class E extends C { constructor() { super(); this.s = new Error('m').stack; } }
p('E', new E().s[0]);
class F { 'constructor'() { this.s = new Error('m').stack; } }
p('F', new F().s[0]);
class G { x = new Error('m').stack; }
p('G', new G().x[0]); p('G', new G().x[1]);
class H { constructor /* c */ (a, b) { this.s = new Error('m').stack; } }
p('H', new H().s[0]);
class I { constructor
(a, b) { this.s = new Error('m').stack; } }
p('I', new I().s[0]);
class J { static { this.s = new Error('m').stack; } static y = new Error('m').stack; static async *z() { yield new Error('m').stack; } }
p('J', J.s[0]); p('J', J.y[0]);
J.z().next().then((r) => p('Jz', r.value[0]));
p('arrow', (() => new Error('m').stack)()[0]); p('arrow', ((a, b) => new Error('m').stack)()[0]); p('arrow', (a => new Error('m').stack)()[0]);
(async () => p('async arrow', new Error('m').stack[0]))(); (async a => p('async arrow', new Error('m').stack[0]))();
const o = { async m() { p('async m', new Error('m').stack[0]); }, *g() { yield new Error('m').stack; }, async *h() { yield new Error('m').stack; }, get x() { return new Error('m').stack; }, ['a' + 'b']() { return new Error('m').stack; }, k: function () { return new Error('m').stack; }, 'q r'() { return new Error('m').stack; } };
o.m(); p('*g', o.g().next().value[0]); o.h().next().then((r) => p('async *h', r.value[0])); p('get', o.x[0]); p('computed', o.ab()[0]); p('k', o.k()[0]); p('q r', o['q r']()[0]);
async function af() { p('af', new Error('m').stack[0]); } af(); function* gf() { yield new Error('m').stack; } p('gf', gf().next().value[0]);
p('top', new Error('m').stack[0]);
