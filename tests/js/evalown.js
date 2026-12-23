// an eval's functions and its own let, const and class
console.log((0, eval)('let y1 = 1; function f1() { return y1; } f1()'));
console.log((0, eval)('const q = 7; class K { m() { return q; } } function f3() { return new K().m(); } f3()'));
console.log(eval('let y4 = 4; function f4() { return y4; } f4()'));
console.log((function () { return eval('let y5 = 5; function f5() { return y5; } f5()'); })());
console.log((function () { 'use strict'; return eval('let y6 = 6; function f6() { return y6; } f6()'); })());
class P { constructor() { this.p = 1; } }
class C1 extends P { constructor() { var a = () => super(); a(); this.q = 2; } }
console.log(JSON.stringify(new C1()));
class C2 extends P { constructor() { var a = () => super(); a(); try { a(); } catch (e) { console.log(String(e)); } } }
new C2();
console.log((0, eval)('class C3 extends P { constructor() { var a = () => super(); a(); this.z = 3; } } JSON.stringify(new C3())'));
globalThis.P = P;
console.log((0, eval)('class C4 extends P { constructor() { var a = () => super(); a(); this.z = 3; } } JSON.stringify(new C4())'));
var [q1, q2 = q1 + 1] = [1]; console.log(q1, q2);
