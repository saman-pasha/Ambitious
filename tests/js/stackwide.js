// lines and columns in long sources: characters of one byte to four and of two units, V8's line ends
const f = (0, eval);
const at = (e) => e.stack.split('\n')[1].replace(/^.*<anonymous>:/, '').replace(')', '');
for (const [name, ch] of [['ascii', 'a'], ['two bytes', '\u00e9'], ['three bytes', '\u20ac'], ['two units', '\u{1f600}'], ['mixed', 'a\u00e9\u20ac\u{1f600}']]) {
  const out = [];
  for (const n of [0, 1, 100, 102, 255, 256, 340, 341, 342, 511, 512, 1022, 1023, 1024, 1025, 3000]) {
    const c = '/*' + ch.repeat(n) + '*/';
    out.push(n + ' ' + at(f(c + ' new Error("m")')) + ' ' + at(f(c + '\n' + c + ' new Error("m")')) + ' ' + at(f(c + '\n' + c + '\n new Error("m") /*' + ch + '*/')));
  }
  console.log(name + ': ' + out.join(', '));
}
for (const [name, nl] of [['LF', '\n'], ['CR', '\r'], ['CR LF', '\r\n'], ['LF CR', '\n\r'], ['CR CR LF', '\r\r\n'], ['U+2028', '\u2028'], ['U+2029', '\u2029'], ['U+202A', '\u202a'], ['VT', '\v'], ['FF', '\f'], ['U+0085', '\u0085']])
  console.log(name + ': ' + [1, 2, 400, 1100].map((n) => at(f('/*' + ('x' + nl).repeat(n) + '*/ new Error("m")')) + ' ' + at(f('/*' + ('\u00e9' + nl).repeat(n) + '*/ new Error("m")')) + ' ' + at(f('/*' + ('x' + nl).repeat(n) + '*/' + (nl > ' ' ? '' : nl) + 'new Error("m")'))).join(', '));
{
  let src = 'var \u00e9 = "\u00fc"; ';
  for (let i = 0; i < 2000; i++) src += 'function f' + i + '(a){return a+' + i + '} ';
  src += 'function boom(n){ if (n) return boom(n - 1) + 1; return new Error("m").stack; } boom(4);';
  console.log(f(src).split('\n').slice(1, 7).map((l) => l.trim().replace(/eval at <anonymous> \(.*?\), /, '')).join(' | '));
}
{
  const e = f('/*' + '\u{1f600}'.repeat(700) + '*/\nnew Error("m")'), p = Error.prepareStackTrace;
  Error.prepareStackTrace = (e, s) => s[0].getLineNumber() + ':' + s[0].getColumnNumber() + ' at ' + s[0].getPosition();
  const g = f('/*' + '\u{1f600}'.repeat(700) + '*/\nnew Error("m")').stack;
  Error.prepareStackTrace = p;
  console.log(at(e), g);
}
