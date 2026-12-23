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
