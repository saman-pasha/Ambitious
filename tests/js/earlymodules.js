// V8's early errors in modules: escaped words, strings that are no names
const t = async (s) => {
  let r;
  try { await import('data:text/javascript,' + encodeURIComponent(s)); r = 'fine'; }
  catch (e) { r = e.constructor.name + ': ' + e.message.replace(/data:[^ ']*/g, 'data:'); }
  console.log(JSON.stringify(s) + ' => ' + r);
};
(async () => { for (const s of [
  'import x fr\\u006fm "data:text/javascript,export default 1"', 'import { default \\u0061s x } from "data:text/javascript,export default 1"', 'import * \\u0061s x from "data:text/javascript,export default 1"',
  'import * as x fr\\u006fm "data:text/javascript,export default 1"', 'import { default as x } fr\\u006fm "data:text/javascript,export default 1"', 'var x; export { x \\u0061s y }', 'export { default } fr\\u006fm "data:text/javascript,export default 1"',
  'export * fr\\u006fm "data:text/javascript,export default 1"', 'export * \\u0061s y from "data:text/javascript,export default 1"', 'export d\\u0065fault 1', 'export { d\\u0065fault } from "data:text/javascript,export default 1"', 'import { d\\u0065fault as x } from "data:text/javascript,export default 1"',
  'im\\u0070ort "data:text/javascript,1"', 'ex\\u0070ort default 1', 'import.m\\u0065ta', '(import.m\\u0065ta)', 'aw\\u0061it 1', 'var aw\\u0061it', 'var x; export { x as "\\uD83D" }', 'export * as "\\uD83D" from "data:text/javascript,1"', 'export { "\\uD83D" as y } from "data:text/javascript,1"', 'import { "\\uD83D" as y } from "data:text/javascript,1"', 'var x; export { x as "\\uD83D\\uDE00" }',
  'export default \\u0061sync function () { }', 'export \\u0061sync function f() { }', 'export default (\\u0061sync () => 1)', 'export l\\u0065t x', 'export v\\u0061r x', 'export default cl\\u0061ss { }', 'export function* g() { yi\\u0065ld 1 }',
]) await t(s); })();
