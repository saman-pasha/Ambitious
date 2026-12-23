# 12as: WebAssembly

**By use** (share of page loads, chromestatus.com, 2026-12-21): a module compiled 6.7%, instantiated 6.5%; of its features: SIMD 0.9%, exceptions 0.9%, reference types 0.8%, typed function references, GC and JS string builtins 0.5% each, threads 0.4%, relaxed SIMD 0.15%, promise integration 0.07%, tail calls 0.03%;
memory64 and several memories none. Here `WebAssembly` is undefined.

Needs nothing but `main`; `Response` in `instantiateStreaming` is 12bo's and `fetch.c`'s. New units under `src/wasm/` (Safe C, with a contract as the other modules have: what the snapshot says of a page's modules: their size, sections, imports, exports, who loaded them), reached from the engine through one header; look at how `src/js/regexp.c` and `src/js/intl.c` hang on the engine.

**Evidence and kit**
- `$S/briefs/12as/api.html` with `api.chromium` (130 lines from Chromium 159): every member, conversion, trap and error's words, `CompileError`s with their byte offsets, `LinkError`s, a trap's stack. To ask Chromium more: `CR_FLAGS=--disable-features=WebAssemblyTrapHandler node $S/briefs/cr-console.js URL` (without the switch this machine ends the tab at a trapped load). The flags and lengths of the names: `$S/briefs/12bu/builtins.chromium`.
- `$S/wasm-kit/` (copy it, do not change it): the official test suite (`testsuite/`, Apache 2.0), `wabt/` (npm's: `parseWat`, `bin/wat2wasm`, `bin/wasm-objdump`), and `node wast.js testsuite/NAME.wast > NAME.js`, which makes of a test script one program that node and `ambitious js` both run; its last line counts. `wast.node`: V8's counts for all 264 files (36,846 passed; where node 22 fails it lacks several memories or 64-bit tables, or a NaN's payload is lost on its way
  through JavaScript). Left out by the tool: `v128` values, which need a wrapper module that compares inside (write it: 24,000 SIMD assertions wait), and the GC proposal's text, which wabt does not read.

In order of value:

1. **The core**: binary format, validation (V8's words and offsets where `api.chromium` has them; that a module is refused matters most), instantiation (imports checked in order, segments, start), and execution: integers, floats to the bit (canonical NaNs, `min`, `max`, `nearest`, conversions; no `-ffast-math` anywhere), memory, tables, globals, `call_indirect`; and what every compiler now emits: sign extension, saturating
   conversions, bulk memory, several values, reference types, mutable globals, extended constants, tail calls. The interface: `Module` (with `exports`, `imports`, `customSections`), `Instance`, `Memory`, `Table`, `Global`, `validate`, `compile`, `instantiate`, the two streaming ones (the MIME type checked), the three errors; exported functions (their `name`, `length`, identity, conversion of arguments, `BigInt` for i64), host functions called back, a script's exception
   through module frames and back, a trap caught by the script.
2. **SIMD** (all of it, relaxed included, as x86-64 Chromium answers), through the compiler's vector types if cicilang has them, else by lanes.
3. **Exceptions** (the new `try_table` and the old `try`/`catch`/`delegate`), `Tag`, `Exception`, `JSTag`; typed function references; GC (structs, arrays, i31, casts) on the engine's collector; JS string builtins.
4. Threads' opcodes on unshared memory; shared memory with 12aw's workers; `Suspending` and `promising`.

**How to run it**: as the JavaScript engine, without machine code (PLAN.md section 11, "The JavaScript rows": what a JIT needs, and why there is none); translate each function once, at first call, into a register form of your own, operands as frame slots, constants folded in, compare-and-branch and load-op pairs fused, and run that; look at how `src/js/vm.c` dispatches and measured itself. Bounds checked on every access. Frames on a stack of the instance's, not on the machine's: recursion ends in V8's `RangeError` and never in a crash. Steps counted as the engine's (`vm->steps`), so that the page's clock
(`js_clock`) and 12bp's limits hold.

**Measure** (in PLAN.md, beside the JavaScript engine's numbers): `fib(32)`, a 200 by 200 matrix product, SHA-256 of 16 MB, an LZ4 decoder: each written once in WebAssembly and once in JavaScript for `ambitious js`; the module at least three times as fast as our own JavaScript; compile time of a 10 MB module (esbuild's) under two seconds, its memory under six times the file.

**Watch for**: hostile modules (the counts and depths V8 limits: 100,000 functions' locals 50,000, 1,000,000 types, a body of 7,654,321 bytes, a module of 1 GB; measure them); a memory of 4 GB declared but not touched must cost nothing; `memory.grow` detaches the old `ArrayBuffer` while a typed array of it is alive; the collector reaching what only a table, a global or a module frame holds; a fuzz of bit flips over the kit's modules, clean under valgrind.

Gates: the kit's core files as one suite in `tests/js/` or a stage of their own (their made programs are 4 MB: keep the scripts and a tool of the repository's own, or a chosen part, small), the counts equal to V8's; `api.html`'s console; six real modules from npm doing their work with node's output (sqlite, a Go program, an Emscripten one with exceptions, a Rust one, one with SIMD, Yoga).
