// the names functions are given: keys, symbols, defaults, assignments, classes
var k = 'z', s = Symbol('sy');
var o = { [k]() { }, [s]: function () { }, get [k + 1]() { return 1; }, set [k + 1](v) { }, [k + 2]: () => 1, [k + 3]: class { }, 'a b': function () { }, "Object.x"() { }, 5: function () { }, [1 + 1]() { }, [Symbol()]() { } };
for (var x of Reflect.ownKeys(o)) { var d = Object.getOwnPropertyDescriptor(o, x); for (var f of [d.value, d.get, d.set]) if (f) console.log(String(x), JSON.stringify(f.name), Object.getOwnPropertyNames(f).join()); }
class A { [k]() { } static [k]() { } get [s]() { return 1; } static [k + 5] = () => 1; static [s] = function () { }; ['q'] = function () { }; }
console.log(A.prototype.z.name, A.z.name, Object.getOwnPropertyDescriptor(A.prototype, s).get.name, A.z5.name, A[s].name, new A().q.name);
var X; (X) = function () { }; console.log(JSON.stringify(X.name));
var log = []; ({ [{ toString() { log.push('key'); return 'k'; } }]: log.push('value') }); console.log(log.join());
log = []; class B { [{ toString() { log.push('key'); return 'k'; } }]() { } [(log.push('second'), 'x')]() { } } console.log(log.join());
log = []; var { [{ toString() { log.push('key'); return 'k'; } }]: { [(log.push('inner'), 'x')]: r } } = { get k() { log.push('get'); return {}; } }; console.log(log.join());
try { f1(); let y1 = 1; function f1() { return y1; } console.log('none'); } catch (e) { console.log(e.message); }
try { (function () { f1(); let y1 = 1; function f1() { return y1; } })(); console.log('none'); } catch (e) { console.log(e.message); }
try { (function g(a = b, b) { })(); console.log('none'); } catch (e) { console.log(e.message); }
try { (function g(a = () => b, b = a()) { return b; })(); console.log('none'); } catch (e) { console.log(e.message); }
try { (function g(a = a) { })(); console.log('none'); } catch (e) { console.log(e.message); }
try { (0, eval)('f2(); let y2 = 1; function f2() { return y2; }'); console.log('none'); } catch (e) { console.log(e.message); }
try { (function () { x++; let x; })(); console.log('none'); } catch (e) { console.log(e.message); }
try { (function () { x += 1; let x; })(); console.log('none'); } catch (e) { console.log(e.message); }
try { (function () { x = 1; let x; })(); console.log('none'); } catch (e) { console.log(e.message); }
try { (function () { (() => x++)(); let x; })(); console.log('none'); } catch (e) { console.log(e.message); }
