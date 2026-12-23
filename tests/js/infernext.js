// the names V8 infers for functions that wait for one past their statement's end: a call takes the last function read
// off, so the others of its arguments are named by the next assignment, declarator, property or class element
function T(f) { return f(); }
function L(n) { for (var i = 1; i < arguments.length; i++) if (typeof arguments[i] == 'function') T(arguments[i]); }
function E(n) { console.log(n + ':' + new Error('x').stack.split('\n')[2].replace(/\(?[^ (]*[\\/]/, '').replace(/\)$/, '')); }
var a, o = {}, k = 'key';
L('one', function () { E('a class with a constructor'); }, function () { });
class M1 { constructor() { this.q = 1; } }
L('one', function () { E('a class with a method'); }, function () { });
class M2 { method() { this.q = 1; } }
L('one', function () { E('an assignment'); }, function () { });
a = function () {};
L('one', function () { E('a member assigned'); }, function () { });
o.p = function () {};
L('one', function () { E('a computed member assigned'); }, function () { });
o[k] = function () {};
L('one', function () { E('a call between'); }, function () { });
L('zero');
a = 1;
L('one', function () { E('a plain declaration'); }, function () { });
var z = 5; if (z) z++;
L('one', function () { E('a block'); }, function () { });
{ let q = function () {}; }
L('one', function () { E('an object'); }, function () { });
var ob = { constructor: function () {}, second: 1 };
L('one', function () { E('three, the first'); }, function () { E('three, the second'); }, function () { E('three, the third'); });
var named = 1;
L('one', function () { E('an arrow function'); }, function () { });
var arrow = () => 1;
L('one', () => { E('an arrow that waits'); }, () => 2);
var after = 2;
[1].forEach(function () { E('one that a call takes'); });
var no = 3;
(function () { E('called at once'); })();
var nor = 4;
!function () { E('called at once, negated'); }();
var neither = 5;
(function () {
  L('one', function () { E('inside one called at once'); }, function () { });
  var inner = 1;
})();
(function () {
  L('one', function () { E('inside one, named outside'); }, function () { });
})();
var outer = 1;
function f() {
  L('one', function () { E('in a function'); }, function () { });
  a = 2;
  L('one', function () { E('at a function\'s end'); }, function () { });
}
f();
a = 3;
L('one', function () { E('a for loop'); }, function () { });
for (var i = 0; i < 1; i++);
L('one', function () { E('a for in'); }, function () { });
for (var j in {}) ;
L('one', function () { E('a destructured declaration'); }, function () { });
var { x1, x2 = 1 } = {};
L('one', function () { E('a destructured assignment'); }, function () { });
[a] = [1];
L('one', function () { E('a compound assignment'); }, function () { });
a += 1;
L('one', function () { E('a template'); }, function () { });
String.raw`x${1}`; a = 4;
L(['array', 1], [function () { E('in an array'); }][0], function () { });
a = 5;
L('one', k ? function () { E('one of two'); } : function () { }, function () { });
a = 6;
L('one', function () { E('a return'); }, function () { });
function g() { return function () { E('returned'); }; }
g()();
var h = g();
L('one', function () { E('a property shorthand'); }, function () { });
var sh = { k };
L('one', function () { E('a getter'); }, function () { });
var ge = { get gg() { return 1; } };
L('one', function () { E('new'); }, function () { });
new Object();
a = 7;
new L('one', function () { E('arguments of new'); }, function () { });
a = 8;
L('one', function () { E('a static field'); }, function () { });
class M3 { static sf = 1; }
L('one', function () { E('a class expression'); }, function () { });
var CE = class { };
L('one', function () { E('the end'); }, function () { });
L('one', function () { E('a pattern of two names'); }, function () { });
var { n1, n2 } = {};
L('one', function () { E('a pattern that renames'); }, function () { });
var { m1: r1 } = {};
L('one', function () { E('a pattern\'s nested name'); }, function () { });
var { m2: { r2 } } = { m2: {} };
L('one', function () { E('an array pattern'); }, function () { });
var [r3] = [1];
a = 9;
L('one', function () { E('an array pattern\'s default'); }, function () { });
var [r4 = 1] = [];
L('one', function () { E('an array in an object'); }, function () { });
var { m3: [r5] } = { m3: [] };
L('one', function () { E('a pattern\'s rest'); }, function () { });
var { ...r6 } = {};
a = 9;
L('one', function () { E('named inside one called at once'); }, function () { });
(function () { var inside = 1; })();
L('one', function () { E('not named inside a declaration'); }, function () { });
function decl() { var outside = 1; }
L('one', function () { E('an arrow called at once'); }, function () { });
(() => { var inside2 = 1; })();
L('one', function () { E('a pattern of a parameter'); }, function () { });
(function ({ r7 }) { })({});
L('one', function () { E('a class\'s constructor among methods'); }, function () { });
class M4 { constructor() { } second() { } }
L('one', function () { E('the last'); }, function () { });
L('one', function () { E('an object\'s spread'); }, function () { });
var ob2 = { ...{} };
L('one', function () { E('a rename with a default'); }, function () { });
var { m4: r8 = 5 } = {};
L('one', function () { E('a rename in an array'); }, function () { });
var [{ m5: r9 }] = [{}];
L('one', function () { E('a nested rest'); }, function () { });
var { m6: { ...r10 } } = { m6: {} };
L('one', function () { E('an assignment\'s rest'); }, function () { });
({ ...a } = {});
a = 1;
L('one', function () { E('an assigned rename'); }, function () { });
({ m7: a } = {});
var { m8: dflt = function () { E('a default\'s function'); } } = {}, { m9 = function () { E('a shorthand\'s function'); } } = {};
dflt(); m9();
var { m10: { m11 = () => { E('an arrow in a nested default'); } } } = { m10: {} }; m11();
L('one', function () { E('an empty pattern'); }, function () { });
var { } = {};
a = 10;
L('one', function () { E('an empty array pattern'); }, function () { });
var [] = [];
a = 11;
L('one', function () { E('a pattern\'s value'); }, function () { });
var [r11] = [function () { E('in a pattern\'s value'); }];
a = 12;
r11();
L('one', function () { E('a pattern\'s call'); }, function () { });
var [r12] = [].concat(1);
a = 13;
