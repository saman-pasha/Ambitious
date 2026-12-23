// where an error in the Function constructor's parameters and body is
const f = (s) => String(s).split('\n').filter((l) => /<anonymous>/.test(l) && !/node:/.test(l)).join(' | ').replace(/\/[^ ():]*\/([^\/ ()]*)/g, '$1').replace(/Object\.<anonymous> \((\S+?)\)/g, '$1');
try { new Function('a = nope', '')(); } catch (e) { console.log(f(e.stack)); }
try { new Function('a = (() => { throw new Error("q") })()', '')(); } catch (e) { console.log(f(e.stack)); }
try { new Function('a = nope,\n b = 1', '')(); } catch (e) { console.log(f(e.stack)); }
try { new Function('a,\n b = nope', '')(); } catch (e) { console.log(f(e.stack)); }
try { new Function('return nope')(); } catch (e) { console.log(f(e.stack)); }
try { new Function('return 1;\n}, nope, function () {')(); } catch (e) { console.log(e.name, e.message); }
try { new (async function () { }.constructor)('a = nope', '')().catch((e) => console.log('async', f(e.stack))); } catch (e) { console.log(f(e.stack)); }
Error.prepareStackTrace = (e, s) => s;
const p = (l, s) => console.log(l, s.getEnclosingLineNumber(), s.getEnclosingColumnNumber(), s.getPosition(), s.getLineNumber(), s.getColumnNumber());
try { new Function('a = nope', '')(); } catch (e) { p('def', e.stack[0]); }
try { new Function('a = (() => { throw new Error("q") })()', '')(); } catch (e) { p('def2', e.stack[0]); p('def2', e.stack[1]); }
