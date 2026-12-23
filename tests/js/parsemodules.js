// V8's early errors in modules, each a data: URL imported
const list = `
export {a}; export const a = 1;
var a; export default class {} export { a as default };
export let a; let b; export {b as a};
let a, b; export {a, b as a};
export {a}; export function a(){};
var a; export function a(){};
export default 1; export default function a(){};
export {a}; export class a{};
let a; export {a, a as a};
var a; function a(){}
export default 1; export default class a {};
export let a; export {a};
var a, b; export default a; export { b as default };
let a; export {a, a};
var a; export default function() {} export { a as default };
export var a; export var a;
export * as a from 'data:text/javascript,1'; let a; export {a}
export * as a from 'data:text/javascript,1'; export * as a from 'data:text/javascript,1'
export * as default from 'data:text/javascript,1'; export default 1
export * from 'data:text/javascript,1'; export * from 'data:text/javascript,1'
export {a} from 'data:text/javascript,1'; export {a} from 'data:text/javascript,1'
let a, b; export {a as 'x y'}; export {b as 'x y'}
let a; export {a as 'x y', a as "x y"}
let a; export {a as 'b'}; export let b;
export let {a, b: a2} = {}; export {a2}
export let [a, a3] = []; export {a3}
export const a = 1, b = 2; export {b}
export async function a(){} export {a}
export function* a(){} export {a}
var a; export {a}; export {a as b}; export {a as b}
export {a as b, a as b}; var a;
export {zz}
export {zz as b}
export {zz, yy}
export {zz as default}
export {zz}; { let zz; }
export {zz}; function f(){ var zz }
export {zz}; { var zz }
export {zz}; { function zz(){} }
function a(){} var a;
function a(){} function a(){}
let a; function a(){}
function* a(){} var a
async function a(){} function a(){}
class a{} function a(){}
import a from 'data:text/javascript,1'; function a(){}
import a from 'data:text/javascript,1'; var a;
import {a} from 'data:text/javascript,1'; let a;
import {a} from 'data:text/javascript,1'; { var a; }
import {a} from 'data:text/javascript,1'; { let a; }
import {a} from 'data:text/javascript,1'; { function a(){} }
import {a} from 'data:text/javascript,1'; function f(){ var a; }
import * as a from 'data:text/javascript,1'; class a{}
var a; import {a} from 'data:text/javascript,1';
function a(){} import {a} from 'data:text/javascript,1';
import a, {a} from 'data:text/javascript,1'
import a, * as a from 'data:text/javascript,1'
import {a, a} from 'data:text/javascript,1'
import {a as b, c as b} from 'data:text/javascript,1'
import {a} from 'data:text/javascript,1'; import {a} from 'data:text/javascript,1';
{ function a(){} var a; }
{ function a(){} function a(){} }
{ function a(){} { var a; } }
{ function a(){} } var a;
function f(){ var a; function a(){} }
function f(){ function a(){} var a; }
function f(){ function a(){} function a(){} }
function f(){ function a(){} { var a; } }
{ var a; } function a(){}
for (var a;0;); function a(){}
function a(){} for (var a of []);
function a(){} for (var a in {});
if (0) var a; function a(){}
var {a} = {}; function a(){}
var [a] = []; function a(){}
var {b: a} = {}; function a(){}
-->
<!--
x\\n--> y
var x = 1; x-->0
var a = 1, b = 2; a<!--b
/**/-->
/*\\n*/-->
function a(){\\n-->\\n}
function a(){\\n<!--\\n}
1 <!-- 2
<!-- x
import {a as function} from 'data:text/javascript,1'
import {function} from 'data:text/javascript,1'
import function from 'data:text/javascript,1'
import * as function from 'data:text/javascript,1'
import a, * as function from 'data:text/javascript,1'
import a, {function} from 'data:text/javascript,1'
import {a as let} from 'data:text/javascript,1'
import {let} from 'data:text/javascript,1'
import let from 'data:text/javascript,1'
import * as let from 'data:text/javascript,1'
import {static} from 'data:text/javascript,1'
import {a as eval} from 'data:text/javascript,1'
import {eval} from 'data:text/javascript,1'
import {arguments} from 'data:text/javascript,1'
import eval from 'data:text/javascript,1'
import * as arguments from 'data:text/javascript,1'
import {a as await} from 'data:text/javascript,1'
import {await} from 'data:text/javascript,1'
import await from 'data:text/javascript,1'
import * as await from 'data:text/javascript,1'
import {yield} from 'data:text/javascript,1'
import {a as yield} from 'data:text/javascript,1'
import {enum} from 'data:text/javascript,1'
import {a as enum} from 'data:text/javascript,1'
import {'a' as function} from 'data:text/javascript,1'
import {'a'} from 'data:text/javascript,1'
import {a as 'b'} from 'data:text/javascript,1'
import {'a' as 'b'} from 'data:text/javascript,1'
import {implements} from 'data:text/javascript,1'
import {a as package} from 'data:text/javascript,1'
import {async} from 'data:text/javascript,1'
import {of} from 'data:text/javascript,1'
import {get as set} from 'data:text/javascript,1'
import {default} from 'data:text/javascript,1'
import {default as x} from 'data:text/javascript,1'
import {null} from 'data:text/javascript,1'
import {true as false} from 'data:text/javascript,1'
import {this} from 'data:text/javascript,1'
import {if as x} from 'data:text/javascript,1'
import {if} from 'data:text/javascript,1'
import {class as class} from 'data:text/javascript,1'
import {new} from 'data:text/javascript,1'
import {1} from 'data:text/javascript,1'
import {a as 1} from 'data:text/javascript,1'
import {a as} from 'data:text/javascript,1'
import {a b} from 'data:text/javascript,1'
import {a,,b} from 'data:text/javascript,1'
import {,} from 'data:text/javascript,1'
import {} from 'data:text/javascript,1'
import {a,} from 'data:text/javascript,1'
import {a} 'data:text/javascript,1'
import {a} from x
import a b from 'x'
import a, b from 'x'
import a, from 'x'
import * from 'x'
import * a from 'x'
import * as from 'x'
import 1
import (
import {l\\u0065t} from 'data:text/javascript,1'
import {\\u0061 as b} from 'data:text/javascript,1'
export {function}
export {if as x}
export {function} from 'data:text/javascript,1'
export {if as x} from 'data:text/javascript,1'
let a; export {a as function}
let a; export {a as if}
export {let}
export {eval}
export {arguments}
export {await}
export {yield}
export {static}
export {static as x}
export {static as x} from 'data:text/javascript,1'
export {'a'}
export {'a' as b}
export {'a' as b} from 'data:text/javascript,1'
export {'a' as 'c d'} from 'data:text/javascript,1'
export {'a'} from 'data:text/javascript,1'
export {if, 'a', let}
export * as function from 'data:text/javascript,1'
export * as 'x y' from 'data:text/javascript,1'
export * from x
export * as
export *
export var function
export function
export function (){}
export class {}
export async function (){}
export async x
export async () => {}
export
export 1
export a
export a = 1
export (1)
export {a} from
export default
export default var a
export default let a
export default const a = 1
export default function () {}
export default function a() {} export {a}
export default class {}
export default async () => {}
export default async function () {}
export default async function* () {}
export default (1, 2)
export default 1, 2
export default a = 1
export default [1]; 
export default function () {}()
export default class {}.name
while (0) export default 3
if (1) export var a;
{ export var a; }
{ export {a} }
{ export default 1 }
function f() { export var a; }
function f() { export default 1 }
if (1) import 'data:text/javascript,1';
{ import 'data:text/javascript,1'; }
{ import a from 'data:text/javascript,1'; }
do export default 1; while(0)
label: export default 1
label: import 'data:text/javascript,1'
label: import('data:text/javascript,1')
() => { import x from 'y' }
{ import('data:text/javascript,1') }
if (1) import.meta
switch (1) { case 1: export var a }
try { export var a } catch {}
with ({}) ;
return
await 1
await
await: 1
var await
let await
function await(){}
class await {}
await = 1
(await) => 1
function f(await) {}
function f() { await 1 }
() => await 1
async () => await 1
function f() { var await }
class A { static { await 1 } }
yield 1
yield
var yield
010
'\\\\1'
delete x
arguments
new.target
this
super()
export let let
export let [let] = []
export const a
export let {a}
html = <a>
#x
`.split('\n').filter(Boolean);
(async () => {
  for (const line of list) {
    const src = line.replace(/\\n/g, '\n').replace(/\\u/g, '\\u');
    let r;
    try { await import('data:text/javascript,' + encodeURIComponent(src)); r = 'ok'; } catch (e) { r = e instanceof SyntaxError ? e.name + ': ' + e.message.replace(/'data:[^']*'/g, 'URL') : 'runs, ' + e.name; }
    console.log((line + ' -> ' + r).replace(/ \(line \d+\)$/, ''));
  }
})();
