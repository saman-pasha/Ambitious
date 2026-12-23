// an error a class made, or Reflect.construct for another constructor, is an error like any other: its class, and the words
// of a message that names it
class Made extends Error { }
class Named extends TypeError { constructor(m) { super(m); this.name = 'Named'; } }
const kinds = { made: new Made('m'), named: new Named('n'), reflected: Reflect.construct(Error, ['r'], Made), plain: new Error('p'), none: new Made() };
const say = (f) => { try { return f(); } catch (x) { return x.name + ': ' + x.message; } };
for (const [k, e] of Object.entries(kinds)) {
  console.log(k, Object.prototype.toString.call(e), String(e), e instanceof Made);
  console.log(' ', say(() => Reflect.construct(e, [])), '|', say(() => Map.prototype.get.call(e, 1)), '|', say(() => new Promise(e)));
}
