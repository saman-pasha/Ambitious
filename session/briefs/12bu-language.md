# 12bu: the language as Chromium 159's V8 has it

Needs on `main`: 12bf (stacks and recursion in `src/js`), nothing else. The language's own built-ins, name by name: Chromium 159 has 3,117 names under them, Ambitious 1,952; 1,283 are missing (727 of them `Temporal`'s, which is package 12bc, and some 100 `WebAssembly`'s, 12as: neither is
yours), 145 are there with other flags, lengths or kinds. node 22 is the reference of `tests/js` until now; **a page sees Chromium's V8, so where node 22 and Chromium 159 differ, Chromium is right**: write a runner that prints a file's lines from Chromium (as `cr-console.js` does; `print` and `console.log` both), and renew only those
`.expect` lines that you have shown to differ, naming each in the commit.

Your evidence is in `/tmp/claude-0/s/892025117140/scratchpad/briefs/12bu/`: `builtins.html` (every own property of every built-in with its flags, kind, length and name), `syntax.html`, `more.html` (251 questions), each with Chromium's answers (`*.chromium`), node 22's (`*.node`) and ours of today (`*.amb`). Run them with
`NODE_PATH=$(npm root -g) node ../cr-console.js file://...` and `sh bin/ambitious script FILE`.

## 0. First of all: what the language's official tests say (measured 2026-12-23 at 644f4bb)

test262 (`/tmp/claude-0/s/892025117140/scratchpad/t262/`, its files under `src/`): 52,505 tests run here, 39,119 pass. Without `Temporal` 6,687 fail; **Chromium 159 passes 5,089 of them: these are your list**, `briefs/12bu/t262-todo.txt` (one line each: the test, what it said here); the other 1,598 fail in both
(`t262-fails-in-both.txt`, with both answers): leave them. `python3 -I run262.py BIN OUT -j 2 -l LIST` runs a list of them by a build's `build/ambitious` (the whole set takes 45 minutes: run a prefix or a list), `node cr262.js OUT -l LIST` asks Chromium. **12bf's compiler came after this measurement: run the list again on your
base before you start, and write the new number into the brief's place in `PLAN.md`.** Few causes make most of it, so take them in this order, each a step with its own gate:

| tests | cause |
|---|---|
| 851 | an anonymous function, arrow, class or generator that is a DEFAULT in a pattern or a parameter, or the right side of an assignment to a name (`let [f = () => {}] = []`, `({ a = class {} } = {})`, `x ??= () => {}`), does not get the name of what it is bound to (`f.name` is `''`); not when it is in brackets of its own |
| 440 | every built-in function can be used with `new` and as a class's parent (`new Math.max()` makes something): only constructors have `[[Construct]]`; V8's words: `Math.max is not a constructor` |
| 407 | annex B's functions in blocks: 12bf has them; what still differs is a sloppy direct eval's (`$S/for-12bf/`, 18 cases with V8's answers in `blockfns.expect`) |
| 354 | `using`, `await using`, `DisposableStack`, `AsyncDisposableStack`, `SuppressedError` (item 3) |
| 360 | `intl402`: `DurationFormat`, `Locale`'s methods, `DateTimeFormat`'s options and ranges, `legacy constructed` ones (item 4; 65 of them want `Temporal`: not yours) |
| 291 | `Array.prototype`'s functions on array-likes and on arrays whose holes, getters, `length` or prototype have effects: read in the standard's order, one `length`, `HasProperty` for each index, the species of `concat`, `filter`, `map`, `slice`, `splice` (39 are `concat`'s) |
| 243 | typed arrays: resized or detached while a callback runs, `from` and `of`, `BYTES_PER_ELEMENT` read-only, canonical numeric strings as keys |
| 205 | iterator helpers: `concat`, `zip`, `zipKeyed`, `includes`, `join`; closing an iterator when an argument is refused |
| 184 | early errors that are not raised: a name declared twice in a block or a `switch`, `import()` where the grammar has none, a class heritage that is an arrow function; a file must be refused before any of it runs |
| 135 | array patterns, spread and `for-of` over an array do not ask `Array.prototype[Symbol.iterator]` when a page has replaced it (the fast path has to look at one flag) |
| 122 | a direct `eval`'s early errors: `arguments` in a class field's initializer, `super()`, `new.target`; its `var` in a function's parameters |
| 123 | `import()`: its second argument (attributes, errors by the promise), always a new promise |
| 114 | `Object.create` and `defineProperties`: a property's absent flags are false (24 and more say writable or configurable where they must not) |
| 98 | `Array.fromAsync`: 12bf has it |
| 61, 58, 49 | `Uint8Array`'s base64 and hex; `DataView`'s `getFloat16` and lengths; `Map`'s and `WeakMap`'s `getOrInsert` |
| 37, 32, 21, 18, 11 | `with`; an assignment's and a compound assignment's order (the reference first, then the value; strict code's undeclared name); `delete x` of a global made by an assignment; the operands' conversions in order |
| 35 | `Symbol.toStringTag` and other constants writable |
| 27 | **tests that never end** (a loop to 2^53 over an array-like of that length, an iterable whose closing throws, `defineProperty(arr, 4294967294)`): each can hang a page |

185 more only say `NO REALM`: `run262.py` has no `createRealm` for `js FILE`; run those as pages (`ambitious script` with an iframe's window, as `cr262.js` does) and see what is left.

**Each item is a step of its own**: finish it with its gates, commit it as `READY: ...`, then go on. In this order:

1. **Faults that node 22 shows too.** `RegExp.$1` to `$9`, `input` (`$_`), `lastMatch` (`$&`), `lastParen` (`$+`), `leftContext`, `rightContext`: accessors on `RegExp`, set by every match that succeeds (`exec`, `test`, `match`, `replace` before its callback, `split`), left alone by one that fails; old scripts read them right after a `test`, and here they are `undefined`. Keep the
   last match's subject and its offsets, never copies: the regular expressions must cost what they did. `GeneratorFunction`, `AsyncFunction`, `AsyncGeneratorFunction` with their prototypes, `Symbol.toStringTag`s, constructors that compile (`new AsyncFunction('a', 'await a')`; EJS, MathJax and others do it), and the prototypes of what they make (`next`, `return`,
   `throw`, on the right object). Constants that cannot be overwritten or deleted (`Math.PI = 3` gives 3 here afterwards), every flag and `length` in `builtins.chromium`. `String.prototype`, `Number.prototype` and `Boolean.prototype` are a String of length 0, a Number 0 and a Boolean false; `Function.prototype()` answers `undefined` (here an internal message); `%TypedArray%` is a
   constructor of its own that holds `from` and `of` and refuses to construct; `Map.prototype` and `Set.prototype` have their `Symbol.toStringTag`; a direct `eval`'s `var` can be deleted; `Function('/*', '*/){')` is refused; an error's own keys come in V8's order; `'x'.repeat(-1)` and `null[Symbol.iterator]` in V8's words (the second prints a symbol's internal number).
   The order of `Object.getOwnPropertyNames` of each built-in, as Chromium has it.
2. **What Chromium has and node 22 has not**: `Array.fromAsync` (node has it), `Promise.try`, `Error.isError`, `RegExp.escape`, `JSON.rawJSON`, `isRawJSON` and the reviver's `context.source`, `Math.f16round`, `Math.sumPrecise`, `Float16Array`, `DataView`'s `getFloat16` and `setFloat16`, `Uint8Array.fromBase64`, `fromHex`, `toBase64`, `toHex`, `setFromBase64`,
   `setFromHex`, `Iterator.concat`, `zip`, `zipKeyed`, `Iterator.prototype.join`, `includes`, `[Symbol.dispose]`, `Map` and `WeakMap`'s `getOrInsert` and `getOrInsertComputed`, `Atomics.pause`, functions without own `arguments` and `caller` (accessors with V8's names on `Function.prototype`), an error's `stack` as an own accessor pair.
3. **Syntax**: `using` and `await using` (blocks, function bodies, modules, `for`, `for-of`, `for-await`; not at a script's top, not in a `case`; `using` stays a name where V8 lets it be one), `SuppressedError`, `DisposableStack`, `AsyncDisposableStack`, `Symbol.dispose`, `Symbol.asyncDispose`: disposal on `return`, `break`, `throw`, a generator's `return()`; the
   same group name twice in different alternatives of a regular expression. V8 has neither decorators nor `accessor` nor `import defer`: refuse them in its words.
4. **Intl**: `Intl.DurationFormat`, `Intl.Locale`'s `getCalendars`, `getCollations`, `getHourCycles`, `getNumberingSystems`, `getTextInfo`, `getTimeZones`, `getWeekInfo` (methods; the old accessors are gone), `firstDayOfWeek`, `variants`; `Intl.v8BreakIterator`. From the CLDR data the other services use (`tools/`; say where each table comes from).

Gates: the three pages as fixtures with Chromium's lines; test262's files for each feature (a shallow clone in the scratchpad, `test/built-ins` and `test/language` by `features:`; the count that passes before and after, each failure left named); `tests/js` with a collection at every chance (`AMB_GC_STRESS`, as its runner does); real libraries that ask for these things
(`core-js`' own tests of what is native, `ejs` in async mode, `is-generator-function`, `co`, `regenerator-runtime`, `decimal.js`, `pako`, `luxon`). Hostile: `using` in 10,000 nested blocks, a disposer that throws in each of 10,000 resources, `Iterator.zip` over 10,000 iterators, a base64 string of 100 MB, `RegExp.leftContext` of a string of 100 MB
in a loop (no copy unless asked). Speed: `make bench`'s script part, a loop of `RegExp.prototype.test` and one of `replace` with callgrind against `main`: nothing dearer. Bring `docs/limitations.md`'s JavaScript row up to date.
