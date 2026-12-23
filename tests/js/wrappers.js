// Number and String objects with a valueOf and a toString of their own
const n = new Number(3); n.valueOf = () => 7;
const s = new String('ab'); s.toString = () => 'zz';
console.log(Number(n), n + 0, String(s), `${s}`, JSON.stringify(n), JSON.stringify(s), JSON.stringify([n, s]), JSON.stringify({ n, s }));
class N2 extends Number { valueOf() { return 9; } }
console.log(JSON.stringify(new N2(4)), JSON.stringify(1, null, n), JSON.stringify({ a: 1 }, null, s));
