// for heads, class heritages, octal escapes, HTML comments, reserved words: V8's early errors in scripts
const list = `
for (const a;0;);
for (const a = 1, b;0;);
for (const a, b = 1;0;);
for (const {a};0;);
for (const [a];0;);
for (let {a};0;);
for (let [a];0;);
for (var {a};0;);
for (var [a];0;);
for (const a of []);
for (const a, b of []);
for (const a = 1 of []);
for (let a = 1 of []);
for (let a = 1 in {});
for (var a = 1 in {});
for (var [a] = 1 in {});
for (const a in {});
for (const a, b in {});
for (let a, b of []);
for (var a, b of []);
class a extends (eval = null) {}
(class extends (eval = null) {})
class a extends (arguments = null) {}
class a extends (eval++) {}
class a extends (--arguments) {}
class a extends (eval += 1) {}
class a extends ([eval] = [1]) {}
class a extends ({eval} = {}) {}
class a extends ((eval) => 1) {}
class a extends (function (eval) {}) {}
class a { [eval = 1]() {} }
class a extends (let) {}
class a extends (yield) {}
class a extends (static) {}
class a extends (package) {}
class let {}
class yield {}
class eval {}
class arguments {}
class static {}
class await {}
(class eval {})
class a extends (function () { with (a); }) {}
class a extends (function eval() {}) {}
class a extends (delete x) {}
class a extends (010) {}
class a extends ('\\01') {}
class a extends ('\\8') {}
class a extends (x = null) {}
'use strict'; ({ "\\1": 42 })
'use strict'; ({ "\\8": 42 })
'use strict'; ({ "\\9"() {} })
'use strict'; ({ get "\\1"() {} })
'use strict'; ({ async "\\1"() {} })
'use strict'; ({ *"\\1"() {} })
'use strict'; ({ ["\\1"]: 1 })
class A { "\\1"() {} }
class A { "\\1" = 1 }
class A { static "\\1"() {} }
class A { get "\\1"() {} }
class A { static "\\8" = 1 }
'use strict'; var { "\\1": x } = {}
'use strict'; ({ "\\1": x } = {})
'use strict'; ({ "\\1"
'use strict'; ({ "\\0": 1 })
'use strict'; ({ "\\00": 1 })
'use strict'; ({ "\\0a": 1 })
'use strict'; ({ "\\08": 1 })
'use strict'; ({ 010: 1 })
'use strict'; ({ 08: 1 })
({ "\\1": 42 })
({ "\\8": 42 })
class A { 010() {} }
"\\1"; "use strict";
function f() { "\\1"; "use strict"; }
function f() { "use strict"; "\\1"; }
function f() { "use strict"; ({ "\\1": 1 }) }
function f() { "\\8"; "use strict"; }
typeof () => {}
void () => {}
!() => {}
-() => {}
+() => {}
~() => {}
delete () => {}
typeof x => {}
void x => {}
!x => {}
typeof async () => {}
typeof async x => {}
++() => {}
--x => {}
() => {} + 1
1 + () => {}
1 + x => {}
1 * () => {}
new () => {}
new x => {}
0 ? () => {} : 1
() => {} ? 1 : 2
() => {} || 1
1 || () => {}
1 || x => {}
1 && () => {}
null ?? () => {}
x = () => {} || 1
() => {}()
() => {}.x
() => {}[0]
() => {}\`\`
async () => {} + 1
1 ** () => {}
1, () => {}
[...() => {}]
isNaN(...() => {})
typeof (() => {})
typeof function () {}
typeof class {}
(async () => { await () => {} })
(async () => { await x => {} })
(function* () { yield () => {} })
(function* () { yield x => {} })
1 in () => {}
1 instanceof () => {}
1 == () => {}
x => {} + 1
x => {} ? 1 : 2
async x => {} || 1
for (let {a: b = let};0;) {}
for (let [a = let];0;) {}
for (let {a: b = let} = {};0;) {}
let [a = let] = []
let {a = let} = {}
let let = 1
for (let let;0;);
for (let let of []);
for (let let in {});
const let = 1
var let = 1
let {let} = {}
let [let] = []
let [...let] = []
let {...let} = {}
class A { m() { let } }
let x1 = let
{ function a(){} function* a(){} }
{ function* a(){} function a(){} }
{ function* a(){} function* a(){} }
{ function a(){} async function a(){} }
{ async function a(){} function a(){} }
{ async function a(){} async function a(){} }
{ async function* a(){} function a(){} }
{ function a(){} function a(){} }
'use strict'; { function a(){} function a(){} }
{ function a(){} let a; }
{ let a; function a(){} }
{ function a(){} var a; }
{ var a; function a(){} }
{ function* a(){} var a; }
{ var a; function* a(){} }
{ class a{} function a(){} }
{ function a(){} class a{} }
{ function a(){} { var a; } }
{ { var a; } function a(){} }
switch (1) { case 1: function a(){} case 2: function* a(){} }
switch (1) { case 1: function a(){} case 2: function a(){} }
switch (1) { case 1: function a(){} case 2: let a; }
function a2(){} function* a2(){}
function a3(){} let a3
let a4; function a4(){}
function a5(){} var a5
function f(){ function a(){} function* a(){} }
function f(){ function a(){} let a }
function f(a){ let a }
function f(a){ { let a } }
try {} catch (a) { let a }
try {} catch (a) { var a }
try {} catch ([a]) { var a }
try {} catch (a) { function a(){} }
try {} catch (a) { { function a(){} } }
try {} catch (a) { for (var a of []); }
if (1) function g1(){}
if (1) function g1(){} else function g1(){}
if (0); else function g1(){}
'use strict'; if (1) function g(){}
if (1) function* g(){}
if (1) async function g(){}
if (1) class g{}
if (1) let g
if (1) let [g] = []
if (1) const g = 1
if (1); else class g{}
if (1); else let g
while (0) function g(){}
for (;0;) function g(){}
do function g(){} while(0)
with ({}) function g(){}
l1: function g2(){}
if (1) l1: function g(){}
while (0) l1: function g(){}
l1: l2: function g2(){}
l1: function* g(){}
l1: async function g(){}
l1: class g{}
l1: let g
'use strict'; l1: function g(){}
l1: l1: ;
let q1; if (1) function q1(){}
if (1) function q2(){} let q2 = 1;
if (1) function q3(){} let q3;
if (1) { let q4; } else function q4(){}
function f() { if (1) function a(){} let a; }
function f() { let a; if (1) function a(){} }
function f(a) { if (1) function a(){} return a }
{ let q5; if (1) function q5(){} }
{ if (1) function q6(){} let q6; }
{ let q7; { if (1) function q7(){} } }
switch (1) { case 1: let q8; if (1) function q8(){} }
for (let q9 of [1]) if (1) function q9(){}
export var a
export default 1
export {}
import 'x'
import x from 'y'
import {x} from 'y'
import * as x from 'y'
import.meta
import.foo
import
import()
new import('x')
{ export var a }
{ import 'x' }
if (1) export var a
if (1) import 'x'
function f() { export var a }
function f() { import 'x' }
<!-- a comment
x1 = 2\\n--> a comment
/* */ --> a comment
/*\\n*/ --> a comment
1 --> 0
`.split('\n').filter(Boolean);
const ev = eval;
for (const line of list) {
  const src = line.replace(/\\n/g, '\n');
  let r;
  try { ev(src); r = 'ok'; } catch (e) { r = e instanceof SyntaxError ? e.name + ': ' + e.message : 'runs, ' + e; }
  console.log(line + ' -> ' + r);
}
