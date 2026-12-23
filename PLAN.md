# Ambitious — Implementation Plan

This is the working plan for building the browser described in
[`reasoning_native_browser_plan.md`](reasoning_native_browser_plan.md) (the
*architecture*). The architecture says what the browser is. This plan says
how it is built: on which facilities of the toolchain, in what order, how
each phase is proven, and which of the architecture's open questions
(its §18) each decision answers.

The plan is a living document. A phase that lands updates its row in §9.
A decision that changes is edited where it stands, and the reason is noted.

---

## 1. What the plan stands on

### 1.1 The toolchain, as it is

| Part | Role in Ambitious | What it provides that the plan depends on |
|---|---|---|
| **cicilang** (1.6.195) | Compiler for every browser module | Safe Modern C (C17/C23) lowered to LLVM IR; the ownership check (`own`, `move`, borrows, `x tie y`); `defer`; `:=`; macros written in cocolog (`#include "m.pl"`, `#cocolog … #end`); **type macros** (`vector<int>`), **C text with holes** (`ccl_c_items/3`), functions made at their first call (`fn_N/3`), calls found by the first argument's type, **autodrop**, of a struct's vectors too |
| **ccllib** | The standard library of that C | `vector`, `array`, `deque`, `list`, `forward_list`, `stack`, `queue`, `priority_queue`, `set`/`multiset`, `map`/`multimap`, the four `unordered_*`. Each is a cocolog macro file. |
| **cocolog** (4.0.4) | Reasoning, contracts, generation | A Prolog in the SWI-Prolog 9.0.4 dialect, with one namespace. It has an MVCC store embedded over ZiguratIP (`--embed DIR`), `library(process)`, `library(html)`/`xml`/`json`, and the flow libraries for charting and debugging Prolog. |
| **ZiguratIP** (1.0.9) | Durable store | MVCC storage engine. It is reached only as cocolog's store, as cicilang reaches it. |
| **Cicili** (3.3.0) | Builds the toolchain | Transpiles cocolog, ZiguratIP's MVCCS and cicilang's native modules. No browser module is written in it. |
| **LLVM** (18) | Back end | Embedded in cicilang through llvm-c. |

**The owner's directive for this repository:** browser modules are written
in cicilang's C with ccllib. `cicilang++` and libc++ are not used.

### 1.2 Constraints that shape every design below

1. **A ccllib element held no pointer** when the design was made (CCLLIB.md's
   decision 2; since cicilang 1.6.141 an element may own what it points to).
   Therefore every browser structure is an *index arena of plain records*,
   and all text lives in byte pools addressed by `(offset, length)`. This is
   the architecture's §2.5 (stable identity) arrived at from the other side.
2. **Instance types did not nest, and a plain struct's instance-typed member
   was not dropped,** until cicilang 1.6.137. Therefore each module's state is
   one *store*. Its type is made by Ambitious's own type macro, generated from
   the module's contract: one struct of own buffers with one drop. Autodrop
   then applies to it like to any ccllib object; and since 1.6.137 to the
   engine's own structs of vectors (the VM, the host, a canvas), so none is
   dropped by hand: the compiler refuses a second drop.
3. **cocolog has one namespace, and every predicate of an included macro
   file is a macro.** Therefore all Prolog that Ambitious defines is
   prefixed: `amb_` for the reasoner and tools, `ambm_` inside the
   generator. The included macro file holds only its entry points, and the
   generator is loaded by a directive, which makes none of its predicates a
   macro. No generated C name equals a macro's name.
4. **The safe part refuses any pointer without an ownership path.**
   Therefore there are no back pointers and no stored borrows. A borrow of a
   store's buffer ends at the next call that may replace the buffer (the
   check finds iterator invalidation at compile time). Hence handles
   everywhere, and borrows that live for a statement or two.
5. **A C text is not preprocessed.** `NULL`, `stdout`, `EOF` and `errno` are
   no names inside generated text, so generated code writes `0` and calls
   runtime helpers instead.
6. **ccllib had no `string`** when the design was made. Ambitious keeps its
   text in the stores' byte pools and its spans; ccllib's `string` (since
   cicilang 0.291) is used where a text is built on its own.

---

## 2. Decisions: the architecture's open questions answered

| # | Question (§18) | Decision |
|---|---|---|
| 1 | Syntax and expansion model of module contracts | A contract is a cocolog file `contracts/<module>.pl` of ground `amb_*` facts (§4). A C unit uses it through the macro file `include/amb.pl`: `amb_interface(dom);` at file scope expands to the module's types and prototypes; `amb_implementation(dom);` (only in the module's own unit) adds the exporters, the invariant checks and the operation table. `store<dom_tag>` is a type macro, so a store is an instance with a drop. |
| 2 | What Cocolog generates directly, what goes through an intermediate format | **At C read time, by cicilang macros:** enums and their name tables, records, handles, the store type and its drop, accessors that check handles, fact exporters, operation prototypes, invariant checks and the request dispatcher. **By the cocolog tool `tools/amb`:** the reasoning schema (`build/schema/<m>.pl`), the contract's Markdown reference and the contract-test expectations. The tool's outputs are deterministic text, and golden copies live in `tests/golden/`. |
| 3 | How versions and generated artifacts are tied to contracts | Each contract has a *fingerprint*: a hash of its canonical text. It is compiled into C (`<m>_contract_hash`), written into the schema (`amb_contract_hash(M, H)`) and stamped on every snapshot. The reasoner refuses a snapshot whose fingerprint differs from the schema it loaded. |
| 4 | Full snapshots, incremental updates, or both | Both. Full snapshots come first (Phase 3), as one fact per line at `(doc, revision)`. Incremental deltas (`+Fact` / `-Fact` between two revisions, from the mutation event log) come in Phase 11, for when snapshot cost becomes measurable. |
| 5 | Identity of revisions and snapshots | A document id (u32) and a revision (u64) that every successful mutating operation increments. A node handle is `{doc, index, generation}`, written in Prolog as `n(Doc, Index, Gen)`. A snapshot is `(Module, Doc, Revision, Fingerprint)`. |
| 6 | How reasoning-requested operations are authorized | The reasoner only *proposes*: it emits `amb_request(Doc, Rev, Op)`. The browser parses it with its own small term reader. An op is accepted only if (a) the contract marks it `may_request`, (b) the revision is the document's current one, (c) every handle is live with a matching generation, and (d) the generated precondition check passes. It then runs through the same C function that every caller uses, and is logged as an event. Anything else is refused with a reason. Cocolog never touches browser memory: the boundary is a process boundary. |
| 7 | Which parts of ZiguratIP are durable truth | **Durable:** history, bookmarks, sessions and tabs, permissions, preferences. **Rebuildable:** search indexes, semantic summaries, resource and cache metadata. **Never stored:** handles, pointers, script heaps. A profile is a cocolog `--embed` store directory. Private browsing uses the memory store, so nothing is written. |
| 8 | Minimum platform and standards target | Linux x86-64 (Ubuntu 24.04) first, headless, rendering to PNG. HTML: the WHATWG tokenizer and the tree-construction modes listed in Phase 4. CSS: a CSS 2.1 core with Selectors 3's simple selectors and combinators. A window, GPU work and other platforms come later. |

Two decisions the architecture implies but does not ask:

- **The reasoning boundary is a process boundary.** The engine binary and
  the cocolog reasoner exchange text: snapshots out, requests back. This
  enforces §2.6 ("Cocolog should not mutate internal browser memory
  directly") and §14 (capabilities) by construction, and it keeps the hot
  paths free of the reasoner.
- **Page content is data, never code.** Every string from a page reaches
  Prolog as a quoted, escaped atom. The reasoner loads a snapshot with
  `read_term`, never `consult`, and accepts only the fact predicates its
  schema declares. A directive, an undeclared predicate or a malformed line
  rejects the whole snapshot.

---

## 3. Architecture as built

```text
                 contracts/dom.pl  (the one source of truth)
                  │                                  │
   cicilang reads src/dom/dom.c                 tools/amb (cocolog)
   #include <amb.pl>                                 │
   amb_implementation(dom);                          ▼
     │ generator (prolog/amb/gen_c.pl)         build/schema/dom.pl
     ▼                                         fact signatures, fingerprint,
   C: enums+names · records · handles ·        rules' interface, docs
      store<dom_tag> + drop · checked accessors ·    │
      fact exporter · invariant checks ·             │
      op prototypes + request dispatcher             │
     │                                               │
     ▼   + hand-written operations                   ▼
   ambitious (engine binary) ── snapshot ──▶ prolog/amb/reason.pl
     ▲    facts @ (doc, rev, fingerprint)     + rules/dom.pl … (derived facts,
     │                                          diagnostics, explanations)
     └──── amb_request(Doc, Rev, Op) ◀─────────┘
           validated (capability · revision · generation · precondition)
           → executed → new revision → event

   durable knowledge: reasoner over a cocolog --embed store (ZiguratIP MVCCS)
```

The three roles stay as the architecture names them:

- **Execution:** cicilang C, the hot paths.
- **Contracts and generation:** cocolog macros, at read time.
- **Reasoning:** cocolog, over snapshots of actual state.

---

## 4. The module contract

The full specification is `docs/contract.md`, written in Phase 1. In short,
a contract is a set of ground facts in one file, every one carrying its
module's name:

| Section (architecture §3) | Facts |
|---|---|
| module | `amb_module(M, Version, Summary)` |
| `TYPES` | `amb_enum(M, Name, [Value…])`, `amb_record(M, Name, [field(F, Type)…])`, `amb_handle(M, Name, Record)` |
| `OWNERSHIP` | `amb_store(M, Store, [table(Record), pool(Name), atoms(Name)…])`, `amb_owns(M, Owner, Owned, How)`, `amb_ties(M, Ref, Store)` |
| `OPERATIONS` | `amb_operation(M, Op, [param(P, Type)…], Result, [pre(Cond)…], [effect(E)…], [may_request])` |
| `INVARIANTS` | `amb_invariant(M, Name, Text, Check)` |
| `EVENTS` | `amb_event(M, Name, [field(F, Type)…])` |
| `REASONING` | `amb_fact(M, Pred/Arity, Table, [ArgSource…], Where)`, `amb_rule_file(M, File)`, `amb_query(M, Name, Goal)` |
| `GENERATION` | `amb_generate(M, [Output…])` |
| `VALIDATION` | `amb_test(M, Name, Kind)` |

The validator (`prolog/amb/contract.pl`) checks:

- every reference resolves;
- names are unique and prefixed;
- ownership has no cycle;
- each fact's arguments map to declared fields;
- each operation's types exist;
- each invariant and precondition names only what is declared.

Its refusals cite the contract file and the fact.

---

## 5. Runtime model

- **Stores.** One per module instance, for example one DOM store per
  document. A store owns all of its records. Records link to each other
  only by handle (`parent`, `first_child`, `next_sibling`, …), never by
  pointer.
- **Handles.** `{doc, index, generation}`. Freeing a record bumps its
  generation, so a stale handle is detected on every access: an accessor
  answers "not live" instead of reading the reused slot.
- **Borrows.** An accessor that returns a pointer is `tie`d to the store.
  cicilang refuses such a borrow if it is used after a call that may replace
  the store's buffers.
- **Revisions and events.** Each successful mutating operation increments
  the document's revision and appends an event record (op, handles, old and
  new values). A failed operation changes nothing and returns a status code.
- **Snapshots.** `amb_snapshot(M, Doc, Rev, Fingerprint).` followed by one
  fact per line.
- **Requests.** Each is a line `amb_request(Doc, Rev, Op).`, accepted or
  refused as §2 decides. The answer names the outcome: `ok(NewRev)`,
  `refused(stale_revision)`, `refused(stale_handle)`,
  `refused(not_requestable)`, or `refused(precondition(P))`.
- **Diagnostics and explanations.** The reasoner answers
  `amb_diag(Kind, Subject, Text)`, and `amb_why(Goal, Proof)` gives the
  proof tree of a derived fact, built from the facts it rests on. This is
  "explain why a node is inside a subtree" (§6.2) and "why a declaration
  won" (§8).

---

## 6. Repository layout

```text
PLAN.md                         this plan
reasoning_native_browser_plan.md   the architecture
Makefile                        build, test, gates (sources toolchain/env.sh)
toolchain/                      Phase 0: pins, bootstrap.sh, env.sh, check.sh, REPORT.md,
                                lisp/str (the shim that lets Cicili build from distro packages)
contracts/                      module contracts: dom.pl, html.pl, css.pl, layout.pl, net.pl, …
prolog/amb/                     the cocolog side, found through COCOLOG_LIBRARY
  contract.pl                   reading and validating contracts
  gen_c.pl                      the C texts the macros emit
  gen_schema.pl                 the reasoning schema and the contract's reference
  reason.pl                     the reasoner: snapshots, queries, explanations, requests
  rules/                        derived rules, one file per module
include/amb.pl, amb.pl.h        the macro file C units include, and the C it needs
src/                            cicilang C
  rt/                           runtime: text output, term writing and reading, process spawn
  dom/ html/ css/ layout/ paint/ net/ a11y/ shell/
tools/amb                       the contract tool: validate, schema, doc, fingerprint
tests/                          contract/ gen/ golden/ exec/ safe/ reason/ integ/ html/ css/ render/
docs/                           contract.md, and one note per module
```

---

## 7. Phases

The order is the architecture's §15. Each phase names its deliverable and
the gate that proves it. A phase is done when its gate is green in
`make test`, not before.

### Phase 0: Freeze and verify the toolchain

- `toolchain/pins`: exact commits and versions of cicili, ZiguratIP,
  cocolog and cicilang, plus LLVM, clang, SBCL and the OS.
- `toolchain/bootstrap.sh`: builds the toolchain from scratch, from
  distribution packages, with no Quicklisp download: Debian's `cl-ppcre`,
  cocolog's `sha1`/`base64` shims, and `toolchain/lisp/str`.
- `toolchain/check.sh`: each tool's version against the pins; cocolog
  answers; cicilang builds and runs a C program and a ccllib program.
- `toolchain/REPORT.md`: the compatibility report, with the gates of
  cicilang and cocolog that were run here and their results.

**Gate:** `check.sh` is green, and the report names every gate run and every
gate skipped.

### Phase 1: The module contract

- `docs/contract.md`: syntax and semantics.
- `prolog/amb/contract.pl`: the validator.
- `contracts/dom.pl`: the first contract.
- `tests/contract/`: one bad contract per rule, each with its expected
  refusal.

**Gate:** the validator accepts every contract in `contracts/` and refuses
each bad contract with its expected message.

### Phase 2: Cocolog macro integration

- `include/amb.pl`: `amb_interface/1`, `amb_implementation/1`, and the
  type macro `store<…>` with `fn_store/3`.
- `prolog/amb/gen_c.pl` and `gen_schema.pl`.
- `tools/amb`.
- Consistency is enforced three ways. A generated prototype makes the
  compiler check each hand-written operation's signature. The generated
  operation table makes the link fail on a missing operation. The
  fingerprint ties the C side to the schema.

**Gate:** a sample module (`tests/gen/`) compiles with cicilang over a sample
contract, and its generated accessors, exporter and dispatcher run. The
generated C text and the schema match `tests/golden/`.

### Phase 3: DOM proof of concept (the first milestone)

- `src/dom/`: Document, Element, Text, Comment and Attribute; create,
  append, insert-before, remove, destroy, set and remove attribute, set
  text; traversal; serialization; events; revisions.
- `prolog/amb/reason.pl` and `rules/dom.pl`: ancestry, accessible names,
  missing required attributes, the consequences of a removal, fact diffs
  between revisions, and `amb_why/2`.
- A full loop in the `ambitious` binary: mutate → snapshot → reason →
  request → validate → apply → new revision.

**Gate:** one test per acceptance criterion of the architecture's §6.3.

| §6.3 criterion | Test |
|---|---|
| 1. contract parsed and validated | `tests/contract`: dom accepted |
| 2. macros generate the interface and schema | `tests/gen` and goldens |
| 3. Cicilang compiles and runs the DOM | `tests/exec/dom_*` |
| 4. ownership and lifetime errors rejected | `tests/safe/*.c`, each refused by cicilang with its expected error |
| 5. mutations preserve invariants | randomized mutation runs, invariants checked after every op |
| 6. snapshot exported | `tests/reason`: the snapshot is valid against the schema |
| 7. queries answer the actual state | queries compared with the C side's own traversal |
| 8. reasoning requests a controlled op | `tests/integ`: advise, apply, re-snapshot |
| 9. stale identities and old snapshots | requests at an old revision and on freed handles, refused |

### Phase 4: HTML parsing

- `src/html/`: the WHATWG tokenizer (data, tag, attribute, comment, DOCTYPE
  states; RCDATA, RAWTEXT and script data; character references) and tree
  construction:
  - insertion modes initial, before html, before head, in head, after head,
    in body, text, in table, in row/cell, after body and after after body;
  - implied elements and implied end tags;
  - foster parenting;
  - the adoption agency algorithm;
  - the list of active formatting elements;
  - fragment parsing;
  - serialization.
- Parse errors become facts with their positions. The parser speaks to the
  DOM through a tree-sink interface, so its output contract is independent
  of DOM storage (architecture §7). cocolog's `library(html)` is evaluated
  and kept as the reference *serializer* in tests. It is not a parser of
  real-world HTML.

**Gate:** the fixture suite, plus a recorded pass rate on html5lib's
tree-construction tests where they can be fetched.

### Phase 5: CSS

- `src/css/`:
  - a tokenizer (CSS Syntax 3) and a parser for rules, declarations and
    `@media` (basic);
  - values: lengths in px, em and %, and colours;
  - selectors (type, universal, class, id, attribute, descendant, child,
    compound) with specificity;
  - the cascade (origin, importance, specificity, order), inheritance, and
    computed style for a core property set, including the `style`
    attribute.
- Explanations: `css_matched/3`, `css_won/3`, and `css_lost/4` with its
  reason. Dependencies from a computed value to its rule and stylesheet.

**Gate:** computed styles of the fixture pages, and an explanation for each
win and loss.

*As built:* the facts are `css_matched/2`, each element's computed style
(`css_style_of/2`), each style's declared values (`css_style_declared/4`,
`css_style_won/3`, `css_style_rgba/3`) and the initial values
(`css_initial/2`), beside the sheets, rules and declarations. The rules derive
`css_computed/4`, `css_won/3` and `css_rgba/3` for every element and property
(§11 says why). `css_explain/3`
gives the winning declaration as written, its selector and its origin, or the
parent a value was inherited from, or the initial value and why. `css_lost/4`
names the step a loser lost at: origin or importance, specificity (as
`spec(A, B, C)`) or order. Beyond the plan, the module has Selectors 4's
functional pseudo-classes, media queries, the HTML presentational hints, and
two diagnostics: WCAG contrast and unused rules. What it simplifies is listed
at the top of `src/css/css.c`; chiefly, border-style is folded into the border
shorthands.

### Phase 6: Layout and rendering

- `src/layout/`: a box tree from the DOM and computed style (display block,
  inline and none), the box model, block layout, and inline layout with
  line breaking.
- `src/paint/`: a paint list (rectangles, borders, glyph runs), a software
  rasterizer and a PNG writer. Fonts come through a native interface: a
  bitmap font first, a platform font library later.
- Facts: `layout_box/6` and `layout_line/…`, and an explanation for each
  width ("why is this box 300px wide").

**Gate:** fixture pages render to PNG, matching golden checksums, and their
layout facts answer queries.

*As built:* the facts are `layout_box/7`, `layout_parent/2`, the margin,
border and padding facts, `layout_width/4` (how a width was found, and from
what), `layout_line/6`, `layout_text/8` and `layout_frag/8`. The rules are:
- `layout_explain_width/2`, which says why a box is as wide as it is (a
  declared width goes to `css_explain/3`, across modules);
- `layout_at/3`, for hit-testing;
- `layout_overflows/3` and `layout_text_overflow/2`, which are also
  diagnostics.

Fonts are vector outlines rather than a bitmap font: six DejaVu faces (sans,
serif, mono; regular and bold, with a synthetic oblique), so every computed
size draws crisply. Not done: floats, positioning, flex and grid as such,
vertical-align, min/max-height, rowspan, bidirectional text. Each is listed at
the top of `src/layout/layout.c`.

### Phase 7: Networking and navigation

- `src/net/`:
  - URL parsing and resolution (a WHATWG subset);
  - `file:`, `data:` and `http:` (HTTP/1.1 over sockets: content-length,
    chunked, redirects with a bound);
  - resource loading for stylesheets and images;
  - origins, with same-origin decisions made in C.
- Facts: resources, dependencies, redirects and origins.

**Gate:** a multi-resource page served by a local server loads, and its
dependency graph is queryable.

*As built:* `ambitious load URL` lists what a page loaded. Every page command
takes a URL or a path, and the page's snapshot gains the loader's section:
- `net_resource/7`, `net_final_url/2`, `net_origin/2`, `net_asked_by/3`,
  `net_hop/3` and `net_image_size/3`;
- the rules `net_depends/2`, `net_cross_origin/2` (opaque origins are neither
  same nor cross), `net_failed/2` and `net_redirects/2`;
- diagnostics for failures, cross-origin resources and redirects.

Not done: https (no TLS), cookies, caching, `@import`, `srcset`, iframes, and
decoding GIF or JPEG pixels (their sizes are read).

### Phase 8: JavaScript integration

- A JavaScript engine behind the `script` module's boundary.
- Host objects and bindings in cicilang C: document, element, text,
  events, timers.
- Event-loop integration. Engine internals stay behind the boundary, and
  only selected metadata reaches the reasoner.

**Gate:** a basic interactive page runs, with DOM interoperability tests,
and the JavaScript rows of the benchmark (§11) are met.

*Revised by the benchmark (§11).* The design had been QuickJS as a native
library. The benchmark put QuickJS and V8's interpreter (V8 `--jitless`)
within 1–2x of each other, with V8's JIT ahead of both. Embedding QuickJS
would therefore buy an interpreter-class engine, at the price of a
50,000-line engine outside the checker. Its host callbacks would also reach
the page through a `void *`, which the checker refuses. This phase builds the
same class of engine in cicilang C with ccllib, designed for speed from the
start (`src/js/`):
- **Values** are NaN-boxed 64-bit words. A double is itself. Undefined, null,
  booleans, and an object's or a string's heap index live in the NaN space.
  A value holds no pointer, so to the checker it is an integer.
- **Compilation.** Source becomes tokens, then a compact AST (an index
  arena). Scopes are resolved, so the compiler knows which variables a closure
  captures. Then stack bytecode is emitted, with a cache slot for each
  property access and global name. The scopes' names are indexed by (scope,
  name) and each function's declarations chained, so that a function of
  40,000 vars or a bundle of 20,000 functions compiles in linear time.
- **Objects** have shapes: a shape is a node of a transition tree (its
  parent, the key it adds, that key's slot). An object is its shape and its
  slots, so `o.x` at a cached site is one comparison and one load. Arrays are
  dense vectors of values. A shape of more than 32 keys is looked in through
  a hash table of its chain's keys, each to its newest entry: the table moves
  down the chain as its object grows and back up as its last keys are deleted
  (each shape knows its key's earlier entry), and every collection drops the
  tables, so an object used as a map, a large JSON object or a script's
  thousands of globals costs a probe a lookup, not a walk of its chain.
- **Strings** are UTF-16 in pools. Names are interned atoms. `+` makes a rope,
  flattened when it is read.
- **Calls** are frames on one value stack. Only captured variables live in
  heap cells.
- **Memory** is the page's arena: freed with the page, under a cap. A script
  past the cap ends with a RangeError. A collector is the first follow-on,
  for pages that run long (Phase 12g's, which runs between a page's tasks).
- **Determinism.** Time is virtual: timers fire in order of their virtual due
  times, and `performance.now()` reads the virtual clock; `Date` adds it to the
  wall clock at the page's start (`AMB_NOW`, in seconds, fixes that). A script's
  each reading moves the clock on by 5 us and the work done since the last (1 ns
  a bytecode), so that a loop that waits on it ends, the same in every run. A
  timer of no delay goes before those that came due in the task that set it, and
  one set more than five deep in timers waits 4 ms, as in Chromium.
  Every script, handler and timer runs under a step budget.
- **The module boundary.** A `script` module with a contract covers scripts
  (source, origin, outcome), console messages, errors, event listeners and
  timers. Its facts are `js_script/4`, `js_console/3`, `js_error/3`,
  `js_listener/3` and `js_timer/4`. No JavaScript object ever reaches a
  snapshot.
- **The DOM's bindings.** A wrapper keeps a node's handle (document, index,
  generation) in its slots, never a pointer. Every DOM call from script is
  one of the DOM module's operations, so the contract's preconditions,
  invariants and mutation log hold for script as they do for the reasoner. A
  stale handle throws. `querySelector` runs the CSS module's compiled
  matcher.
- **The event loop.** Classic scripts run in document order after the parse
  (no `document.write`, no parser blocking). Then come DOMContentLoaded and
  load, then timers in virtual time. `ambitious click PAGE SELECTOR`
  dispatches a click.
- **Reasoning.** The DOM's mutation log says what script changed. The script
  facts say what ran, what failed and what listens. The new rules find a click
  listener on an element that takes no focus (accessibility), uncaught errors,
  and timers that never settle.
- **Gate.** A counter button and a list built by script, both run and
  re-snapshotted. Interoperability tests for `getElementById`,
  `querySelector`, `textContent`, `setAttribute`, `appendChild`, `classList`
  and events. On the benchmark: `tools/bench/js/suite.js` faster than QuickJS
  on each workload, and the scripted pages faster than Chromium.

*As built, 8a: the engine* (`src/js/`: `vm.c`, `compile.c`, `builtins.c`;
`ambitious js FILE`):
- **The language.** ES2020's statements and expressions: classes with fields,
  accessors, static members and `super`; destructuring, spread and rest;
  default parameters; template literals, tagged ones included; optional
  chaining and nullish coalescing; labels; for-in and for-of. Strictness comes
  from a directive prologue and is inherited by nested functions; class code
  is strict. Not read, each a SyntaxError that names it: generators, async
  functions, modules, `with`, BigInt, direct eval. A regular expression
  literal makes a RegExp whose methods throw.
- **The interpreter**, shaped by the benchmark (§11, `docs/benchmark.md`):
  - a comparison and its jump are one instruction, one opcode per relation;
  - a local's own instructions compare it with an integer and jump, add,
    subtract, multiply or take the remainder with an integer or a second
    local, or return it;
  - a plain call pushes no `this` (CALL0), and a closure's frame is built in
    place, by a flag set when the closure was made;
  - simple instructions go straight to the next one, and only an instruction
    that can throw passes the exception check;
  - the switch covers every byte, so its jump has no range check;
  - loops test at their foot;
  - inline caches cover arrays' named properties.
- **The gate.** `make test-js` runs `tests/js/*.js`, checking each line
  against V8's output (`node NAME.js > NAME.expect`), the slow paths of each
  fast instruction among them. The suite: faster than QuickJS on 8 of 8
  workloads (§11).

*As built, 8b: the page's scripts* (`contracts/script.pl`, `src/script/`):
- **The module is `script`**, and its facts are `script_*`. A contract's facts
  begin with its module's name, and `js_` is the engine's C namespace.
  - What ran: `script_run/4` (the element, the source, how it ended) and
    `script_url/2`.
  - What it wrote and threw: `script_console/3` and `script_error/3`, the
    latter with where the error was thrown (a script, a listener, a timer).
  - What listens and what is set: `script_listener/3`,
    `script_window_listener/2`, `script_capture/2`, `script_timer/4` and
    `script_timer_of/2`.

  The rules derive `script_failed/2`, `script_uncaught/3`,
  `script_click_unfocusable/2`, `script_unsettled/2` and `script_listens/3`.
  `advise` reports four things: a click listener on an element a keyboard cannot
  reach, an error nothing caught, a script that did not run to its end, and a
  timer that keeps the page from coming to rest.
- **The host.** The engine reaches the page through `vm->host`, a struct of
  typed pointers to the page's stores. The safe part stores a borrow only
  where it can follow it. So a command fills the host where it declares the
  stores (`SCRIPT_HOST`), never in a function that is given them.
- **The bindings.**
  - A node's wrapper is a host object holding the node's index and generation,
    one wrapper a node. A destroyed node's wrapper is stale, and using it
    throws.
  - The tree: `parentNode` to `childNodes`; `appendChild`, `insertBefore`,
    `removeChild`, `replaceChild`; `remove`, `before`, `after`, `append`,
    `prepend`, `replaceWith`; `contains`, `cloneNode`.
  - Attributes: get, set, remove, has and toggle, and the reflected ones (`id`,
    `className`, `href` ...).
  - Content: `textContent` and `innerHTML`. `innerHTML` is parsed by the HTML
    module as a fragment and copied in through DOM operations. `outerHTML`
    serializes.
  - `classList`; `style`, the style attribute's declarations; `dataset`.
  - Queries: `querySelector(All)`, `matches` and `closest` run the CSS module's
    own matcher. Also `getElementById`, `getElementsByTagName` and
    `getElementsByClassName`, and `create{Element,TextNode,Comment}`.
  - Events: `addEventListener` with capture and once, `removeEventListener`,
    `dispatchEvent`, `click()`, `Event`, `CustomEvent`, `preventDefault`,
    `stopPropagation`. An `on*` attribute or property is a handler.
  - `window`: the timers, `requestAnimationFrame`, `location` and
    `navigator`.

  What differs from a browser:
  - node lists are arrays, read once, not live;
  - a checkbox's checked state is its attribute, so the cascade's `:checked`
    and the reasoner see a click's change (a field's typed value is kept apart
    from its attribute, as in a browser);
  - `getComputedStyle` reads the inline style, and `getBoundingClientRect` is
    empty, because the scripts run before the cascade and layout;
  - there are no Promises and no `fetch`, and an inserted script does not run.
- **The event loop** is as designed: the scripts in document order, then
  `DOMContentLoaded` and `load`, then the timers in virtual time up to a
  horizon of 10 s.
  - A click runs the listeners on its path, capturing then bubbling.
  - A checkbox's or radio's state changes before the click, and its `input`
    and `change` follow. A label's control is clicked after the label.
  - `--click SELECTOR` adds clicks after the scripts to any page command.
    `ambitious script PAGE` and `ambitious click PAGE SELECTOR` print what the
    scripts did.
- **At rest.** Before the snapshot, each timer's state is recorded, and the
  nodes no tree holds are destroyed.
- **The gate**, `tests/integ/script.sh`:
  - the two DOM interop pages' consoles must be Chromium's own, 41 and 20
    lines with their uncaught errors (`tests/pages/*.chromium`, written by
    `tools/bench/console.js`);
  - the counter, clicked twice and queried again;
  - the list a script builds and a timer trims;
  - the diagnostics.

  The benchmark's scripted page is in §11.

### Phase 9: Accessibility and developer tools

- `src/a11y/`: an accessibility tree with roles and names (from content,
  `alt`, `aria-label`, `aria-labelledby`, `<label for>`).
- Rules for missing names, broken references, inconsistent roles and
  heading order.
- `ambitious inspect`: DOM, style, layout and resources, plus `--query`
  and `--why`.

**Gate:** diagnostics on fixture pages, each naming its nodes and its rule.

*As built:* the facts are `a11y_node/5`, `a11y_parent/2`,
`a11y_explicit_role/1`, `a11y_heading/2`, `a11y_focusable/1`, `a11y_ref/4`
and `a11y_bad_role/2`. The rules add `a11y_missing_name/2`,
`a11y_broken_ref/3`, `a11y_heading_jump/3`, `a11y_nested_interactive/2`,
`a11y_duplicate_id/3`, `a11y_explain_name/2` and `a11y_outline/2`. Proofs
now name their variables A, B, ... and show a bodiless clause as `[rule]`,
so a proof prints the same each run. Not done: aria-describedby
descriptions, states and properties (checked, expanded), live regions, and
accname's recursion through embedded controls.

### Phase 10: ZiguratIP persistence

- A profile is a cocolog `--embed` store holding history, bookmarks,
  sessions, permissions and preferences, with retention and deletion
  rules.
- Private browsing uses the memory store.
- The profile store is isolated from page snapshots.

**Gate:** knowledge written by one process is read by the next; a private
session writes nothing; deletion removes what it names.

*As built:* the profile is a keeper process, as the reasoner is, over its own
store. The page snapshots stay in the reasoner's memory store, so the two never
meet; the test shows the reasoner answering `no` about a profile fact. The
engine asks the keeper only two things, a site's denied kinds and a visit to
record. The commands are `history`, `bookmarks`, `bookmark`, `forget` (`URL`,
`--site`, `--since`), `permit SITE KIND allow|deny`, `retain DAYS` and
`profile GOAL`. AMB_NOW fixes the clock for tests. Not done: sessions restored
into tabs (there are no tabs), and preferences that change rendering.

### Phase 11: Compatibility, security, performance

- More standards and interoperability tests.
- A security audit of the boundaries: the snapshot quoting, the request
  validation, capabilities.
- Profiles of the hot paths, and incremental snapshots.
- A measure of reasoning overhead against plain browsing.

**Gate:** measured numbers and documented limitations.

*As built:*
- **Numbers.** `docs/performance.md` has every stage, measured by `ambitious
  bench` on three pages. For a page of ordinary size the reasoner costs two to
  four times what loading and drawing it costs, about 40 to 90 ms. At 400,000
  facts, reading the snapshot is nearly all of it.
- **Audit.** `docs/security.md` covers the five boundaries (snapshots,
  requests, network, profile, memory and processes), each with its test, and
  the four gaps the audit closed.
- **Limitations.** `docs/limitations.md`, module by module.
- **Not done.** Incremental snapshots (deltas from the mutation log), rule
  bucketing in the cascade, and a faster deflate. Each is named in
  `docs/performance.md` with what it would save.

### Phase 12: The limitations closed

`docs/limitations.md` lists, module by module, what Phase 11 left undone. This
phase does it. Every package keeps `make test` GREEN and adds the tests that
prove its work. When the benchmark's pages change, §11's rule holds: a lost
row changes the implementation. Each package owns its files, so packages can
be built side by side and merged without touching each other's.

- **12a Network** (`src/net/`, `contracts/net.pl`, `tests/net/`):
  - `https:` through the system's OpenSSL: TLS 1.2 and 1.3, SNI, the
    certificate chain and host name verified, a CONNECT proxy from
    `https_proxy`. TLS is the one part a library gives: a TLS of the
    browser's own would be its least trustworthy code. Decoders stay in the
    checked language;
  - cookies (RFC 6265bis: Domain, Path, Secure, HttpOnly, SameSite, expiry),
    kept in the profile's directory when there is one;
  - an HTTP cache (Cache-Control, Expires, ETag and Last-Modified
    revalidation);
  - gzip and deflate content codings, over the painter's own inflate;
  - IPv6 literals; IDNA's punycode; `srcset`'s candidate chosen.
  - Facts for cookies and the cache's answers.

  Then (12m): the URL standard's basic URL parser whole (`src/net/url.c`:
  its state machine, percent-encode sets, IPv4 and IPv6 hosts, the
  serializer, the URL API's getters and setters, origins), IDNA as UTS #46
  has it (the mapping table, NFC, the validity, joiner and bidi rules),
  application/x-www-form-urlencoded, and `<picture>`'s sources
  (`net_picture_source/2`). Gates: WPT's urltestdata (904/904), toascii
  (87/87), IdnaTestV2 (2675/2675) and setters (278/278); a picture page's
  images against Chromium's (22/22).

  Then (12q): HTTP/2 over TLS, offered by ALPN beside http/1.1 as Chromium
  offers it (`src/net/h2.c`: RFC 9113's frames, flow control both ways, PING,
  RST_STREAM, GOAWAY and the streams it left unprocessed asked again, padding,
  Chromium's SETTINGS, window and priority tree; HPACK whole, `src/net/hpack.c`,
  encoding by Chromium's policy); a page's parts the concurrent streams of one
  connection an origin; HTTP/1.1 connections kept alive and reused, six to an
  origin at most, a request on a reused one the server closed asked once again
  on a new one; br (the painter's Brotli decoder, fuzzed against libbrotli and
  unchanged) and zstd (`src/net/zstd.c`, RFC 8878) codings, asked for as Chromium
  asks; each request's fields Chromium's, in its order and case. Gates: RFC
  7541's examples and Chromium's own header blocks (`tests/exec/net_hpack`),
  zstd against libzstd's frames and 11,700 broken ones (`tests/exec/net_zstd`),
  frames and conversations broken at random (`tests/exec/net_h2`), and a page of
  thirty parts over one connection, its header blocks Chromium's field by
  field, with GOAWAY, resets, a server that refuses h2, redirects across the
  protocols, a proxy's tunnel, the cache and cookies, coded and broken bodies
  and HTTP/1.1 kept alive (`tests/integ/net-h2.sh`). The page loads in 16 ms
  over HTTP/2 and 25 ms over HTTP/1.1 kept alive, from 92 ms
  (`docs/performance.md`). HTTP/3 waits for a TLS library with QUIC
  (`docs/limitations.md`).
- **12b Encodings** (`src/html/encoding.c`, generated tables): the WHATWG
  Encoding standard's decoders. That is UTF-8, UTF-16LE and BE, the
  single-byte encodings, and Shift_JIS, EUC-JP, ISO-2022-JP, GBK and
  gb18030, Big5 and EUC-KR. The encoding is sniffed from the BOM, the HTTP
  charset, then a meta prescan, else windows-1252. A document is transcoded
  to UTF-8 before the tokenizer, and its encoding is a fact. Then:
  - a meta past the first 1024 bytes counts while the document is in its
    head section, as Blink's look for one reads on (the tree builder's
    restart in its encoding, 13.2.3.4);
  - an encoding nothing declares is guessed from the bytes as Chromium's
    detector guesses one: Japanese, Korean and Chinese by their commonest
    characters, sixteen single-byte encodings by the likelihood, in bits, of
    their letters in the languages each is written in, a misread word
    counting against one, else windows-1252.

  Gate: Chromium's encoding and text for 45 pages
  (`tests/integ/encoding.sh`).
- **12c The tree builder** (`src/html/tree.c`, `contracts/dom.pl`):
  - foreign content: SVG and MathML elements in their namespaces, with the
    adjusted names and the integration points;
  - template contents, a fragment of the template's own;
  - the 2025 select rules.

  Gate: html5lib's foreign, template and select cases pass.
- **12d Images** (`src/paint/image.c`): JPEG (baseline and progressive, the
  chroma subsamplings, restart intervals) and GIF (LZW, transparency,
  interlace, the first frame) decoded and drawn. Gate: fixtures checked
  against an independent decoder. Then (12k): every GIF frame composed as
  Chromium composes it (disposal, transparency, delays, loop counts), and
  WebP (`src/paint/webp.c`: lossless, lossy with fancy upsampling, alpha,
  the extended format, animation), an animation drawn at the frame it
  shows once the page is at rest; held to Chromium's frames (WebCodecs'
  ImageDecoder) and Pillow's pixels, and fuzzed.
- **12e Accessibility** (`src/a11y/`, `contracts/a11y.pl`):
  - descriptions (aria-describedby, title);
  - states and properties (checked, selected, expanded, pressed, disabled,
    required, invalid, current, values of ranges, ...);
  - live regions;
  - accname's recursion through embedded controls;
  - visibility from the cascade, `::before` and `::after` content (and its
    alternative text) in names, HTML's constraint validation
    (`a11y_validity/2`; a pattern read by the script engine's regular
    expressions), aria-owns reordering the tree, inherited presentation:
    `tests/pages/a11y-more.html`'s tree is Chromium's.

  With their facts and the rules that find faults in them.
- **12f Rendering** (`src/css/`, `src/layout/`, `src/paint/paint.c`):
  - CSS:
    - the properties behind floats, positioning, flex and grid, plus
      vertical-align, overflow, z-index, min/max sizes, opacity, visibility,
      transforms, border styles and colours a side, backgrounds and shadows;
    - `calc()` and custom properties, and rem against the root's font size;
    - `@supports`, `@layer`, `@import` and `@font-face`;
    - the pseudo-classes of state (from the event model), `::before` and
      `::after`, `:has()`;
    - `color-scheme`, a page's `<meta name=color-scheme>`, the system
      colours and `light-dark()` in the scheme each element is used in, the
      user agent's links, marks and form controls in them, and the canvas the
      root's scheme gives (Chromium's values for each scheme).
    - `@keyframes` and the animations' and transitions' properties, each
      animation evaluated at the page's rest time (Web Animations' phases and
      iterations, CSS Easing's functions, a keyframe's own easing, implicit
      keyframes, values interpolated by their kinds), its value over every
      declaration but the important ones and explained as the animation's;
      held to Chromium's values and drawing with each animation at 10 s
      (`tests/integ/cssref.sh`, `tests/integ/paintref.sh`).
    - `@property`: a registered custom property's initial value, its
      inheritance or not, a value its syntax refuses taken as unset, its value
      computed by its syntax (lengths px, colours, angles, numbers, lists), and
      registered ones interpolated in animations (unregistered ones discrete).
    - `@scope`: rules matched below their nearest scoping root (its roots'
      selectors, or a style element's parent) and above its limits, `:scope`
      and `&` as Chromium ranks them, and scope proximity in the cascade
      between specificity and order, which the reasons name.
    - the `-webkit-` names Chromium keeps as aliases of standard properties,
      and `-webkit-text-fill-color`, an inherited colour whose currentcolor
      each element takes from its own `color` (the word kept through
      inheritance, CSS Color 4), with which glyphs and decorations are filled.
  - Layout: floats; positioning (relative, absolute, fixed, sticky); flex;
    grid; vertical-align; min/max-height and percentage heights; rowspan;
    writing modes and bidirectional text; hyphenation; kerning. Then (12j):
    grid's named lines and areas (`grid-template-areas`), column and dense
    auto-flow, and Grid 1's track sizing (11.4-11.8) with spanning items;
    flex's first and last baseline alignment and a flex container's
    baseline; sticky boxes placed as at rest by Chromium's rules; an inline
    element's fragments as a containing block; UAX #9 bidi by characters
    (embeddings, overrides, isolates, brackets, `dir=auto`, `bdi`); each
    held to Chromium's boxes (`tests/integ/boxes.sh`).
  - Paint: border styles, background images, box and text shadows, opacity,
    transforms, clipping; outer and inset shadows, elliptical and
    percentage radii, `background-clip` and `background-origin` (`text`: a
    block's background drawn through the coverage of its text's glyphs); `filter`
    and `backdrop-filter` (Blink's colour matrices and transfer functions in
    sRGB, blur, drop-shadow, a backdrop's blur mirrored at its edges); 3D
    transforms (4x4 matrices, a parent's perspective, each plane drawn
    through its homography, backface-visibility as Chromium tests it, the
    planes of a preserve-3d space drawn far to near) and the individual
    transforms; a zoomed page drawn at the device's px from a copy of its
    box tree with every length scaled, its text set at the larger size; dashed and
    dotted borders laid round rounded corners as Blink lays them (its dash
    ratios, its path's start, Skia's arc lengths), and the corners where
    unlike sides meet split along their diagonals (Blink's miters), each
    held to Chromium's screenshot of a fixture page region by region
    (`tests/integ/paintref.sh`); the fonts a page asks for (TrueType parsed at
    load); the built-in faces Chromium draws with on Linux (subsets of
    Liberation Serif, Sans and Mono for serif, sans-serif and their
    fontconfig aliases, of DejaVu for monospace and by name), each code point
    a face lacks drawn by the face Chromium falls back to, with Chromium's
    line metrics for fallback glyphs, its leading and its monospace default
    size (13px). Then (12l), text:
    - Liberation's italic faces and DejaVu Sans Mono's obliques, and
      Chromium's slant where a family has none.
    - Built-in faces that carry Latin, Greek, Cyrillic and the symbol
      blocks, 1,419 to 2,444 code points each, packed in arrays of short
      literals (toolchain finding 28).
    - What they lack is drawn from the machine's fonts in fontconfig's order,
      as Chromium falls back: Inter, WenQuanYi, Loma, FreeSans and FreeSerif,
      Unifont, then Noto Color Emoji for emoji, which is measured but not
      drawn.
    - CFF and CFF2 outlines, for system fonts and web fonts, read as
      Chromium's FreeType and font sanitizer read them.
    - WOFF2 web fonts, through a Brotli decoder of their own
      (`src/paint/brotli.c`).
    - Each held to Chromium's boxes and drawing on its own fixture pages
      (italic, coverage, symbols, scripts, emoji, cff, woff2).
- **12g JavaScript** (`src/js/`):
  - Promises and the microtask queue; async functions and `await`;
    generators;
  - Symbol and the iteration protocol;
  - a regular-expression engine, and the String methods over it;
  - Proxy and Reflect; typed arrays; weak collections; BigInt; `Intl`
    (Locale, NumberFormat, DateTimeFormat, PluralRules, ListFormat,
    RelativeTimeFormat, DisplayNames, Segmenter, Collator; the locale-
    sensitive methods of Number, BigInt, String, Date and Array) over CLDR's
    data for 29 languages, each test's output node's line for line;
  - modules; `with`; direct `eval`; and in pages, `<script type=module>`
    and import maps (each module run as HTML orders it, fetched as Chromium
    would: CORS, the strict MIME check, its console lines), held to
    Chromium's consoles (`tests/integ/script-modules.sh`);
  - a garbage collector, run at task boundaries, where no native holds an
    object unrooted: for `ambitious js`, and for pages, the script host's
    values among its roots (each unit's, `src/script/script.h`), every
    scripted page's console and facts held unchanged with a collection at
    every boundary, and memcheck clean so (`tests/integ/script-gc.sh`,
    `tests/exec/script_gc`). Then inside a running script too, at its loops'
    turns (every jump back), when the host's own call into the engine is the
    only C code below (`vm->depth` at the host's `gc_live_depth`), the running
    microtask and the WeakRefs' kept targets (AddToKeptObjects, let go at the
    checkpoint's end) among the roots: a loop of 20 million objects peaks at
    44 MB, not 2.8 GB (`tests/js/gcloop.js`; the stress gate collects every
    256 allocations at the loops' turns as well).

  Then (12p): `Function.prototype.toString` gives a function's source text,
  the exact slice ECMA-262 2019 has (functions, arrows, methods, getters and
  setters, classes, async functions and generators, `Function`'s and `eval`'s
  code; a native's `function name() { [native code] }`, a bound function's
  `function () { [native code] }`); a TypeError for calling, constructing,
  iterating, destructuring or reading through what is no function or object
  names the expression as V8's call printer writes it (each error site's span
  kept with the code, the span parsed again when it throws: member chains,
  calls, computed keys, `this`, optional chains, `super`), else the value in
  V8's words; and an array's or an arguments object's elements keep
  attributes of their own (`defineProperty`, `freeze`, `seal`,
  `preventExtensions`, accessors, a non-configurable element stopping
  `length`, a read-only `length` stopping appends), each built-in that writes
  elements taking the standard's steps, which throw where V8 throws. Gates:
  `tests/js/tostring.js`, `errors.js` and `array-attrs.js`, node's output line
  for line.
- **12h Scripts** (`src/script/`):
  - live node lists;
  - `getComputedStyle` and `getBoundingClientRect` over a style and layout
    run on demand;
  - `fetch` and XMLHttpRequest through the loader; inserted scripts;
    `document.write`;
  - keyboard, focus and pointer events; forms' submission;
  - `MutationObserver` from the DOM's mutation log;
  - custom elements and shadow DOM;
  - the window's history, storage, screen and `matchMedia`.

  Done as planned (src/script/view.c, fetch.c, input.c, observe.c,
  custom.c, window.c): each fixture's console held to Chromium's line for
  line; a user's actions (`--click`, `--dblclick`, `--focus`, `--type`,
  `--key`) applied at load; rules over forms sent insecurely, observers
  never disconnected, custom-element names never defined and credentials
  written to storage; storage kept in the profile, its values never in
  the facts.
- **12i Reasoning and the profile**:
  - a reasoner process kept for a session, which takes snapshot deltas from
    the mutation log;
  - the reasoner sandboxed: resource limits, no network, a syscall filter;
  - tabs, and sessions restored into them;
  - preferences that change rendering: base font size, colour scheme,
    reduced motion, zoom.
- **12o SVG** (`src/paint/svg.c`, `src/paint/svg.h`; SVG's properties in
  `contracts/css.pl`, the box's `svg` scene in `contracts/layout.pl`):
  - the cascade computes SVG's properties (fill and stroke, their opacities,
    the stroke's width, caps, joins, miter limit, dashes and offset, the fill
    and clip rules, stop-color and -opacity, clip-path, text-anchor), reads
    presentation attributes as author rules of specificity 0 (a bare number a
    length's px), and the outermost svg's width and height as its box's;
  - layout sizes an svg as Chromium does (its natural size and its viewBox's
    ratio; inline, a block or positioned) and makes its subtree a scene in
    user space: every shape and path command (arcs too), transforms (the
    attribute's, a declared CSS one's), viewBoxes and preserveAspectRatio,
    nested svgs, use and symbol (a use's tree inheriting from it), gradients
    and clips resolved (objectBoundingBox through the element's box), text
    and tspan placed (x, y, dx, dy lists, text-anchor by chunks);
  - paint draws a scene as Skia does: curves flattened at the device's px,
    strokes made outlines (joins with their tangents' miter limit, caps, a
    hairline's alpha), dashes cut where SkDashPath cuts them over
    SkContourMeasure's chords, coverage over sixteen rows a pixel under either
    fill rule, groups with an opacity or a clip drawn in layers (a clip-path's
    mask times its bounding box's, as Blink's two clips multiply), the svg's
    content at whole CSS px;
  - SVG documents as images (img, CSS backgrounds, picture's sources): read
    by a small XML parser into a document of their own, cascaded with their
    own style elements, drawn at their natural size scaled into the box (a
    viewBox alone fitted into it), their natural size the loader's fact.

  Gate: `tests/pages/svg.html`, `svg-paint.html`, `svg-text.html`,
  `svg-image.html` and, zoomed 1.5, `svg-zoom.html`, each held to Chromium's
  screenshot region by region (`tests/integ/paintref.sh`: 37, 40, 9, 11 and
  9 regions agree); `tests/exec/svg_render` (path data, coverage, natural
  sizes, scenes, hostile documents; valgrind clean).
- **12r Quirks mode** (`src/html/tree.c`, `contracts/dom.pl`; the quirks in
  `src/css/css.c` and `src/layout/layout.c`, a broken image's in
  `src/paint/paint.c`; `document.compatMode` in `src/script/input.c`, the
  body's client size in `src/script/script.c`):
  - the document's mode decided by the tree builder as HTML 13.2.6.4.1 has it
    (the public and system identifier lists; limited-quirks for XHTML 1.0's
    transitional and frameset DOCTYPEs and HTML 4.01's with a system
    identifier), kept on the document node (`dom_set_mode`), a fact
    (`dom_mode/2`, `dom_document_mode/2`), a fragment parsed in its document's
    mode, and `document.compatMode`;
  - the Quirks Mode Standard's quirks as Blink applies them, each measured in
    Chromium first: hashless colours and unitless lengths for the properties
    that take them (never through `border`, `font`, `background`, `inset` or a
    function); class and id selectors without ASCII case (the rules' keys and
    `getElementsByClassName` too); `:hover` and `:active` alone holding of
    links alone; Chromium's quirks sheet
    (a table resets the text's properties and takes the body's colour, a text
    field and a textarea are sized by their border box, a form's bottom margin,
    a floated image's 3px); the line height quirk, in limited-quirks mode too (a
    block's strut on a line with its own text or on a list item's lines, an
    inline box's on a line with its text or an edge's border or padding, a
    forced break's on a line of nothing else); Blink's quirky margins (the user
    agent's of a p, a heading, a list, a blockquote, a pre) left out at the
    start and the end of the body and of a table cell; the html element and the
    body filling the viewport, their margins as they collapse taken off, and a
    percentage height taken through the blocks of an auto height up to them; a
    cell's height its border box's; a nowrap cell of a length's width at least
    that wide; no wrap around an img in an auto-width cell's min-content; an
    empty table's height none; a broken image of a declared size a box of it
    (one dimension the other's too), its alt text laid out and drawn in it as
    Blink's fallback has it; the body's `clientWidth` and `clientHeight` the
    viewport's, the root element's its own (CSSOM View's quirk);
  - in every mode, as the quirks' pages need them: a cell's `nowrap` and an
    image's `align` left or right (a float) read as presentational hints.

  Gate: Chromium's mode for 107 document starts (`tests/exec/quirks_mode`,
  `tools/bench/doctypes.js`; the four whose system identifier is empty kept as
  the standard has them); `tests/pages/quirks-*.html`, quirks-mode pages and one
  limited-quirks page, held to Chromium's boxes (337 of 337), regions (35 of 35)
  and computed values (156 of 156, `:hover` measured with the mouse over the
  page: `tests/pages/NAME.hover`); the mode's facts (`tests/integ/quirks.sh`);
  every standards-mode page unmoved.
- **12s Container queries and counter styles** (`src/css/css.c`,
  `src/css/css.h`, `contracts/css.pl`, `prolog/amb/rules/css.pl`; the
  containers' layout, their restyle and the list markers in
  `src/layout/layout.c`), each measured in Chromium first:
  - `container-type` (normal, size, inline-size; scroll-state read and kept,
    never answered), `container-name` and the `container` shorthand, computed
    as Chromium serializes them. A size or inline-size container has that
    containment (its content counts for nothing in its inline size; a size
    container's auto height is as if it held nothing), makes a formatting
    context of its own, and its counters and quotes are its subtree's (style
    containment);
  - `@container [name] <condition>`: width, height, inline-size, block-size,
    aspect-ratio and orientation, in plain (`min-`, `max-`), boolean and range
    syntax (either way round, a value between two); `and`, `or`, `not`,
    parentheses, a list of queries; `@container` nested, inside `@media` and
    around it; `style()` over custom properties. A query asks the nearest
    ancestor of its name whose type has the axes its features need (an element
    itself, for its pseudo-elements); none, or one not sized, is unknown, which
    is false. The matches whose condition fails are kept, unmet
    (`css_container_unmet/2`, `css_container_query/3`, `css_rule_container/2`;
    an unused rule is not one of them, a `container_unmet` diagnostic names
    them);
  - the units cqw, cqh, cqi, cqb, cqmin, cqmax, against the nearest container
    of each axis, the small viewport's without one;
  - `@counter-style` and its descriptors: system (cyclic, numeric, alphabetic,
    symbolic, additive, fixed and its first value, extends), symbols,
    additive-symbols, negative, prefix, suffix, range, pad, fallback (a cycle
    of them ends at decimal), speak-as read and ignored; Chromium's limits
    kept (120 symbols a representation, a pad of 120 at most, its integers'
    range). Every style Chromium predefines (62 names: its UA sheet's and the
    algorithms it writes in C++, the CJK longhands, Hebrew, Armenian, Ethiopic
    numeric), for `list-style-type` (a name or a string) and `counter()` and
    `counters()`.
    A marker of text is the style's representation with its prefix and suffix,
    outside ending at the content box as Chromium places it, its right-to-left
    letters in order; disc, circle, square, the disclosure triangles and the
    styles extending them are shapes, as before.

  The cycle between style and layout is broken as Chromium breaks it, by
  interleaving: a size query needs the container's size, which needs the
  styles. The cascade cannot know a size, so it answers what it can (style
  queries; size queries unknown, which is false; container units the small
  viewport's), keeps every @container rule's match with its answer, and keeps
  its working state for the store (`css_cq`: each node's matches and records,
  the style table and its sharing). Layout, at each container whose content
  box it has sized (its width; a size container's height too, definite or as
  if empty) and before it lays out the children, calls
  `css_container_restyle`: the subtree's matched lists are rebuilt from the
  kept matches, their conditions asked again, the styles made through the
  same shared table (a style that reads container units keyed by their bases
  too), and layout's tables take the changed nodes' and pseudo-elements'
  styles and its generated content again, from the counters it entered with.
  No subtree is laid out twice for it, and a page without `@container` or
  container units does nothing more. Rejected: laying the page out, then
  cascading each container's subtree again and laying out again until nothing
  changes. That lays each container's subtree out twice or more, so a page of
  containers costs twice as much, and a cycle needs a cap.

  Cost (callgrind's instructions, `ambitious bench`, before and after):
  without containers, the cascade from -1.6% (a11y) to +1.8% (medium,
  scripted), mostly the two new properties every style holds (155 values a
  style, from 153), and layout from -0.5% (news) to +1.4% (scripted). On a
  page of 200 cards, each a container whose rules lay it out, size its title
  and generate a badge (`cards-cq`), the restyles are 3.3M instructions, 8.6%
  of its layout (16.5K a container: matched lists and conditions 1.2M, styles
  made 0.7M, generated content walked again 1.1M), and its cascade 14% more
  than the same page's with no container and its narrow rules written plainly
  (`cards-plain`: 12.3M against 10.8M); its cascade and layout together
  (50.8M) are less than the plain page's (55.2M), the containment sparing the
  grid its items' contents. Wall time, ms, the cascade and layout, before
  and after (the medians of seven rounds of ten runs, the two binaries in
  turn, on a shared machine): news 0.36 and 0.28, then 0.37 and 0.27;
  layout.html 0.51 and 0.39, then 0.50 and 0.40; style 0.42 and 0.19, then
  0.43 and 0.19; a11y 0.55 and 0.31, then 0.57 and 0.28; medium 1.69 and
  1.70, then 1.65 and 1.64; large 4.86 and 16.52, then 5.18 and 16.54;
  scripted 2.20 and 6.96, then 2.01 and 6.81; cards-cq 0.82 and 2.86 (its
  @container rules skipped), then 1.04 and 2.94; cards-plain 0.86 and 2.96,
  then 0.86 and 3.01.

  Gates: `tests/pages/container.html` (boxes, 49 of 49), `container-paint.html`
  (regions, 37 of 37), `container-values.html` (computed values, 125 of 125),
  `counter-styles.html` (boxes, 126 of 126), `counter-markers.html` (regions,
  48 of 48), `counter-values.html` (computed values, 27 of 27);
  `tests/exec/counter_styles` (the 62 styles from 0 to 123456789 and below 0,
  and the test's own 33 rules, invalid ones among them, with names in other
  cases and unknown ones, as `counter()` writes them and as markers: 4,716
  lines, Chromium's line for line), `tests/exec/container_queries` (the
  restyle case by case; valgrind clean); layout.html's markers as Chromium
  draws them (8.8% of their region's pixels differed; none do), and the
  ordered lists' of quirks-margins.html and a11y-states.html (66 and 60
  pixels of their regions differed; 4 and 0 do).
- **12t SVG, the rest of it** (`src/paint/svg.c`, `src/paint/svg.h`; a glyph's
  outline in `src/paint/font.c`; SVG's new properties in `contracts/css.pl` and
  `src/css/css.c`; an SVG image element's picture fetched by `src/net/net.c` and drawn
  through the loader paint passes, `amb_svg_draw_with`), each measured in Chromium
  first, Blink's and Skia's sources deciding where the specs leave room:
  - patterns as a fill, stroke or text's paint (patternUnits, patternContentUnits,
    viewBox and preserveAspectRatio, patternTransform, href inheritance of attributes and
    content): each tile drawn as Skia rasterizes a picture shader's, at its matrix's
    scale (reckoned in floats) rounded up to whole px, then sampled bilinearly, repeated;
  - markers (marker-start, -mid, -end and the marker shorthand; markerUnits, refX and
    refY, orient's auto, auto-start-reverse and angles, viewBox, markerWidth and
    markerHeight, overflow) at the places Blink's SVGMarkerDataBuilder finds, a closed
    subpath's ends bisecting its closing segment and its first, the viewport's clip not
    anti-aliased; paint-order between fill, stroke and markers;
  - masks (maskUnits, maskContentUnits, mask-type, CSS's `mask: url()`): the content's
    Rec. 709 luminance (or alpha) in eight bits, its region a clip Skia rounds to whole px;
  - image elements: raster pictures (from the mipmap level Chromium's decode cache picks,
    sampled bilinearly) and SVG ones (laid out in the viewport, a document without a
    viewBox stretched there from its natural size), preserveAspectRatio, CSS's width and
    height, data: URLs;
  - filters (filterUnits, primitiveUnits, regions and subregions rounded out, in, in2 and
    result, SourceGraphic and SourceAlpha, color-interpolation-filters): feGaussianBlur as
    Skia's three box passes (SVG's windows, summed whole and divided once), feOffset,
    feFlood, feComposite (arithmetic too), feMerge, feColorMatrix, feBlend (every mode),
    feDropShadow and feComponentTransfer, each result kept in eight bits and converted
    between linearRGB and sRGB as Skia's colour filters convert it; CSS's filter
    functions on an SVG element made their shorthand primitives; a text's and an
    image's bounding boxes for objectBoundingBox units;
  - vector-effect: non-scaling-stroke; the geometry properties from CSS (r, cx, cy, rx,
    ry, x, y, width, height, `d: path()`); switch's conditions; a text's stroke, its
    rotate lists, textLength (spacing and spacingAndGlyphs), textPath (href,
    startOffset, its anchor, glyphs off its ends dropped), dominant-baseline, and runs
    turned, skewed or stretched drawn as their outlines; strokes no wider than a device
    px drawn as Skia's anti-aliased hairlines.

  Gate: `tests/pages/svg-pattern.html`, `svg-marker.html`, `svg-mask.html`,
  `svg-filter.html`, `svg-embed.html`, `svg-textpath.html`, `svg-props.html` and
  `svg-boxes.html`, each held to Chromium's screenshot region by region
  (`tests/integ/paintref.sh`: 34, 29, 33, 42, 14, 19, 17 and 23 regions agree), and
  `svg-zoom2.html`, each kind drawn again at a zoom of 1.5 (17 of 17); 12o's pages
  unmoved (37, 40, 9, 11 and 9);
  `tests/exec/svg_render` (scenes of each, a pattern's tile, a mask, a filter and a
  hairline drawn, documents of patterns, masks and markers of themselves and of filters
  and text past every bound; valgrind clean).
- **12u Frames** (`src/shell/frame.c`, `src/shell/frame.h`, `src/script/frames.c`,
  `contracts/net.pl`; the iframe's box: its user agent's border in `src/css/css.c`, its drawing
  in `src/paint/paint.c`'s replaced content, a 3D border of currentcolor in `src/layout/layout.c`;
  an iframe srcdoc document's mode in `src/html/tree.c`; the run split and the hooks in
  `src/script/script.c`, the pipeline in `src/shell/main.c`):
  - each iframe's document: its srcdoc (about:srcdoc, the parent's base URL, UTF-8, never in
    quirks mode by its DOCTYPE), else its src fetched by the page's loader as a document (its
    own encoding sniffed, its own mode; an HTTP error's body shown, with Chromium's console
    line; a failed fetch Chromium's error page, which draws nothing and fires no load), else
    about:blank (quirks mode); a page framing its own URL let do it once, not twice over
    (Chromium's self-reference rule); `loading=lazy` over http: and https: beyond 4000px of the
    viewport left unloaded at rest (Chromium's distance, measured; file: and srcdoc never lazy);
    its parts fetched by a loader of its own, at any depth, up to 32 frames a page;
  - styled and laid out in its iframe's content box as its viewport (its own initial
    containing block, media queries and viewport units), the classic scroll bars its
    overflowing content makes taking their 15px from it and laid out again until they hold
    (none for scrolling=no or a root that clips), and drawn into the content box, clipped:
    twice, over black and over white, so that paint lays it over the page with what it left
    transparent showing through (a frame's canvas is transparent unless its root's colour
    scheme is not its iframe's); the scroll bars as Chromium's headless shell draws them with
    its scroll bars shown (measured: track, arrows, a thumb of round ends 3px in, its length
    the track's less 6px by the share shown, 17px at least, the dark scheme's colours);
  - the iframe's own box: the user agent's `border: 2px inset` (an inset, outset, groove or
    ridge border of currentcolor drawn from #eeeeee, as Blink draws it: the hr's too),
    frameborder as Blink's ToInt() reads it, width and height;
  - each document its own VM, realm and window (src/script/frames.c): parent, top, frames,
    length, the frames by index and by name, frameElement, name, contentWindow and
    contentDocument; one realm's objects seen in another through a membrane of the engine's
    proxies whose traps run in the owner's VM; a document of another origin (a file:'s
    own, a sandbox's without allow-same-origin, another host's) offering only HTML's
    cross-origin properties, else Chromium's SecurityError; postMessage with a structured
    clone and its MessageEvent (data, origin, source), a target origin checked as the message
    is dispatched; sandboxed scripts refused with Chromium's console line, and noscript drawn;
    the order Chromium runs them in (the page's parse, its DOMContentLoaded, each frame's
    scripts, load at its window and at its iframe, the page's load, then every frame's timers
    and tasks as one event loop in virtual time);
  - the frames as facts (`net_frame/6`, `net_frame_parent/2`, `net_frame_fetch/2`,
    `net_frame_viewport/5`, `net_frame_sandbox/3`, `net_frame_quirks/1`), the rules over them
    (`net_frame_of/2`, `net_frame_failed/2`, `net_frame_depth/2`, `net_frame_scrolls/2`), and
    `advise` naming a frame that failed, was blocked or is lazy, and a sandbox that keeps a
    frame's scripts off.

  Gate: `tests/pages/frames*.html`, each held to Chromium: the pages' boxes (22 of 22), their
  regions (22 of 22, the frames' scroll bars shown: `tools/bench/shot.js --scrollbars`), each
  frame's boxes in its own viewport (53 of 53, `tools/bench/frameboxes.js`), and the consoles of
  scripts across frames and realms, read from a file and served over HTTP from two origins, line
  for line (22, 9 and 11 lines); the facts and the diagnostics (`tests/integ/frames.sh`);
  `tests/exec/frames` runs the pages' frames through the pipeline under valgrind.
- **12x Layout's rest** (`src/layout/layout.c`; a flex or grid container's last baseline in `contracts/layout.pl`, a
  fieldset's `min-width: min-content` and justify-items' and -self's first and last baseline in `src/css/css.c`), each
  measured in Chromium first, where it and the specs part Chromium deciding:
  - list markers: an inside marker begins the list item's first line, or, when its first in-flow box is a block, takes
    a line of its own before it (Chromium's inline marker box in an anonymous block of its own: docs/limitations.md had
    Chromium setting it in that block's first line, which measured it does not); an outside one by the first line
    however deep, a nested list's too, or a flex or grid container's first baseline, a line in a box that clips (or a
    container's baseline) setting it in a line of the list item's own, unclipped; with no line, at the list item's top,
    the list item at least that line's height (an empty `<li>`);
  - a fieldset's legend wider than its content box: the fieldset's min- and max-content widths take the legend's, the
    user agent's `min-width: min-content` holds a fieldset of a declared width as wide, and with `min-width: 0` the
    legend overflows the border box from its start (right to left, from the right), the top border left out behind it;
  - a flex container's last baseline (8.5: its last line's last-baseline items', else its last item's) for an item
    aligned on its last baseline, and both baselines in the order the lines and items are drawn (a reversed direction
    or wrap-reverse), as Chromium finds them; an inline-block over a flex or grid container takes that container's
    first baseline unless its last is its last-baseline items' (measured);
  - grid: baseline alignment (align-items and -self baseline and last baseline: a row's group sharing a baseline at
    the row's start, or its end, each item's contribution to its rows with the shift; justify-items and -self's
    fallbacks start and end) and a grid container's own baselines (10.1); its own min- and max-content widths from its
    items placed as its layout places them and its columns sized by the track sizing algorithm under a min-content and
    a max-content constraint (11.5's spans in increasing order, 11.5.4's flexible tracks, 11.7.1's size of an fr), as
    Chromium runs it -- its items' contributions taken as in a layout, not the spec's limited ones; an item's minimum
    contribution as Chromium has it (a width of its own, a min-width, a scroll container, the tracks' fixed maximums),
    min-width and max-width holding its contributions and its stretched width;
  - a sticky inline element at rest, unscrolled: its fragments' union its box, the block whose lines hold it its
    containing block, its fragments, text, atomic boxes and strips moved;
  - the quirks' layout: an inline-block's, a float's met in a line, an inline image's and a block-level image's
    percentage heights taken of their block's definite height, through the blocks of an auto height up to the body in
    quirks mode (an inline-block's min-height and max-height too, in every mode); a list item whose first child is a block-level ul or ol has its
    outside marker on a line of its own (Blink's NeedsOccupyWholeLine, quirks mode alone); a body that fills keeps its
    last child's bottom margin through its bottom under a min-height; and in every mode the body's overflow is the
    viewport's when the root's is visible, so a body that clips makes no formatting context and clips nothing.

  Gate: `tests/pages/markers-nested.html` (boxes 82 of 82, from 4; regions 82 of 82, from 56), `legend-wide.html` (37
  of 37, from 17; regions 37 of 37, from 18), `flex-lastbaseline.html` (126 of 126, from 79), `grid-sizing.html` (490 of
  490, from 249: twenty track lists, each as a float, an inline-grid, `width: min-content` and `max-content` and a block,
  items spanning one to three tracks of text and fixed widths; `tools/gen-grid-sizing.py`), `grid-baseline.html` (97 of
  97, from 63), `sticky-inline.html` (33 of 33, from 22; regions 33 of 33, from 3), `quirks-heights2.html` (27 of 27,
  from 9), `quirks-lists.html` (92 of 92, from 0; regions 92 of 92, from 80), `quirks-bodyclip.html` (5 of 5, from 1;
  regions 5 of 5, from 4), `quirks-bodymin.html` (4 of 4, from 3) and `body-overflow.html` (5 of 5, from 0; regions 5
  of 5, from 2), each held to Chromium's boxes (`tests/integ/boxes.sh`) and drawing (`tests/integ/paintref.sh`); every
  other page's boxes and regions unmoved; `lists.png` and `geometry.png` of `tests/golden/render/` moved towards
  Chromium's drawing (an empty list item's marker).
- **12w SVG effects on HTML boxes, paint's rest** (`src/paint/paint.c`, `src/paint/svg.c`,
  `src/paint/svg.h`; a box's effects and a cloned or clipped inline element's boxes in
  `src/layout/layout.c` and `contracts/layout.pl`: the box fields fx and clone, the fragment field
  clip; `box-decoration-break` and CSS Masking's longhands in `src/css/css.c` and
  `contracts/css.pl`, their initial lists in `prolog/amb/rules/css.pl`), each measured in Chromium
  first:
  - SVG's filters, clipPaths and masks on an HTML box (`filter`, `clip-path` and `mask` by `url()`):
    layout writes a box's effects for its border box as svg.c writes a scene's groups
    (`amb_svg_effects`): its user space from the border box's top left, a CSS px a unit, the border
    box its bounding box (userSpaceOnUse regions, clips and masks measured landing from the border
    box's corner, a border included). Paint draws the box on black and on white into a layer as far
    as its filters reach and through them (`amb_svg_fx`): the filter's list in its order, a run of
    functions as before and a url()'s filter between them, then the clip, then the mask. A url()
    naming no filter, and an empty filter, are passed over (`url(#missing) blur(2px)` blurs). A mask
    naming none masks the box away. A filter's user space has its origin at whole CSS px (the
    layer's: a box at 20.5 x 20.25 filters from 21 x 20, zoomed 1.5 from 31.5 x 30). A clip on a
    box is its shapes' union alone, not held to their bounding box as an SVG element's is (an
    ellipse's top row half covered, not a quarter). On SVG elements a filter's list may mix url()s
    and functions too, each stage a group inside the next's, a run of functions given the region of
    the stage before it;
  - `box-decoration-break: clone` (and its -webkit- name): each fragment of an inline box wrapped in
    every edge. A line the box continues on starts with its start edges, as text-indent would, and
    the fragment there ends with its end edges past the content. Chromium's line break makes no room
    for them (a fragment measured 28.8px past a 240px line). Each fragment's backgrounds, borders,
    radii and shadows are its own (a gradient restarts, an image is placed in each). Inline fragments
    are now drawn in the order their elements open, ancestors first: a nested span's background had
    been hidden under its parent's where both closed on one line;
  - a background that repeats within its painting area is one pattern (Skia's image shader, Blink's
    DrawImageTiled): each pixel sampled bilinearly across its tiles' edges (10px gradient tiles at a
    3.5px offset meet in a pixel half of each), a gradient's tile rasterized as a picture shader's
    (its size rounded up to whole px), a band along an axis it does not repeat along snapped to whole
    px, an image drawn smaller from the deepest mip level still at least the tile's size (Chromium's
    decode cache: a 96 x 32 logo tiled at 24 x 24 from its own pixels, not from the 24 x 8 level);
  - a basic shape or geometry box in an inline element's `clip-path`: its reference box the element's
    first fragment's border box, as Chromium's is (inset(0 0 50% 0) on a span over two lines keeps
    the top half of its first line and nothing of its second); every fragment it holds (its own, a
    nested element's, its text) drawn together and held to the shape, as a block's stacking context
    is (a clip box made once for the element, which each fragment names);
  - CSS Masking's mask layers: `mask` the shorthand of `mask-image`, `-position`, `-size`, `-repeat`,
    `-origin`, `-clip`, `-composite` and `-mode`, lists with their -webkit- aliases, computed as
    Chromium serializes them (an item for each layer of mask-image, a longhand left at its initial
    value too, positions as object-position's, two repeats one keyword, one size's height auto, a
    mask element's URL quoted). A gradient layer is drawn as a background layer is (the same code,
    `pt_layer_one`), its alpha or its luminance the mask; a mask element's layer its group's
    coverage; anything else transparent (a picture is not fetched: Chromium's CORS fetch fails on a
    file: page too); the layers composited from the lowest, each by its operator (source-over,
    source-out, source-in, xor);
  - the planes of a preserve-3d space ordered pixel by pixel, as Chromium's compositor splits them
    with a BSP tree: each plane drawn onto black and onto white (the rectangle it drew kept), each
    pixel the planes reach laid from those it shows, the farthest first, by their depths there (z
    over w at the point the inverse homography finds); a space whose drawings would pass 60 MB drawn
    plane by plane, by their middles' depth. An untransformed box that preserves 3D is now seen
    through its parent's perspective, as its children's planes are in Chromium.

  Gates against Chromium: `tests/pages/svgfx-html.html` (regions, 61 of 61) and, zoomed 1.5 and
  between px, `svgfx-zoom.html` (22 of 22); `clone.html` (boxes 25 of 25, regions 25 of 25) and
  `clonevals.html` (computed values, 12 of 12); `bgseams.html` (regions, 16 of 16); `clipinline.html`
  (boxes 28 of 28, regions 28 of 28); `mask-html.html` (regions, 27 of 27), `mask-zoom.html` (10 of
  10) and `maskvals.html` (computed values, 71 of 71); `planes3d.html` (regions, 10 of 10). Every
  earlier page's boxes, regions and values are as they were; the golden renders that moved
  (inline-cb, paint, fracimg, fracimg-zoom, bgtext, animpaint, svgfx-zoom, transforms) moved nearer
  Chromium's screenshots; the new pages render valgrind clean.

  Cost (callgrind's instructions, `ambitious render`, before and after): the cascade 1.5% more
  (news 4.42M to 4.49M, layout.html 5.53M to 5.62M, style 4.78M to 4.86M), the eight new
  properties every style holds (182 values a style, from 174); layout and paint within 0.1%
  (news's layout 14.33M and its paint 5.87M, both). Wall time, ms, paint (`ambitious bench`, the
  medians of five rounds of ten runs, the two binaries in turn, on a shared machine): the pages
  whose effects are now drawn, each box drawn onto black and onto white on canvases of the page's
  size, about 1.3 ms an effect: `svgfx-html` 7.6, then 45 to 49; `mask-html` 10.2, then 33 to 36;
  `clipinline` 0.8, then 6.8. The pages that draw less now: `bgseams` 17.2, then 5.9 to 7.1 (a
  pattern sampled, not tile by tile); `planes3d` 254 to 260, then 20.5 (a plane's rectangle kept,
  not its canvas). On the way, the black and white canvases are filled at once and what a box drew
  is found a row at a time, each compared whole first, and a clip-path's pass reads only the rows
  its context changed, for every box that draws so: `filters` 69, then 54; `clippath` 47, then 14;
  every page's pixels as they were (163 renders, byte for byte).
- **12v Text shaping** (`src/paint/shape.c`, `src/paint/shape.h` and `src/paint/shape_data.h`,
  which `tools/gen-shape.pl` writes from perl's Unicode tables; the shaper's entry and font
  fallback in `src/paint/font.c`, its glyph runs in `src/paint/font.h`; the built-in faces'
  layout tables by `tools/gen-font.py`'s OpenType subsetter in `src/paint/font_data.h`; runs
  measured and each text fragment's glyphs in `src/layout/layout.c` and `contracts/layout.pl`;
  the glyphs drawn in `src/paint/paint.c`), measured in Chromium first, HarfBuzz's and Blink's
  sources deciding where it left room:
  - text shaped as HarfBuzz shapes it for Chromium: the normalizer (decomposed and composed by
    the face's cmap, marks ordered by their classes), the plan of each font, script and
    direction (its features in the shaper's stages: ccmp, locl, the Arabic joining forms,
    rlig, calt, clig, liga, rclt; kern, mark, mkmk, curs, dist, abvm, blwm), GSUB's eight
    lookup types and GPOS's nine, GDEF's classes and the lookup flags, the kern table where a
    run's script has no GPOS kern, Arabic joining from the context about a run, Hebrew's and
    Thai's own steps; 553 strings in 12 of the machine's fonts and a cursive one of the tests'
    own shaped as HarfBuzz 15 shapes them, glyph for glyph (`tests/exec/shaping`), a mark
    taking its base's offset across the line as it is attached (a cursive chain's, if that
    came first), as HarfBuzz 15 has it;
  - the built-in faces keep their GDEF, GSUB and GPOS, cut to their glyphs and those their
    substitutions reach; `--web ... layout`, `gpos` and `curs` write web fonts with them (the
    last with a cursive attachment of its own, which no font on the machine has);
  - font fallback as Blink's: a grapheme drawn whole by one face, the family's faces first,
    then the system font for the first code point of the first hole left (a right-to-left
    run's holes in visual order: its last first), each taking what it draws; a line's height
    from the fonts its runs used;
  - layout measures each run of pieces as Blink's ShapeText shapes it (one font, across an
    inline element's edge unless a margin, border or padding on that side or its
    vertical-align breaks it; one direction; in the paragraph's text as context): a pair's
    kerning across an edge on its first glyph, a ligature across one drawn by its first
    letter's element, letter-spacing turning ligatures off, the kerning before the space a
    line ends at dropped; each item of a line (a text node's run) placed at its width
    rounded up to a 64th of a px, as Blink places its LayoutUnits;
  - each text fragment keeps its run's glyphs (`frag.glyphs`: glyph, face, pen), which paint
    draws from a cache keyed by face and glyph at Skia's quarter pixel; a fragment with none
    (a placeholder's, a marker's, text an ellipsis cut) is shaped by paint.

  Gate: `tests/pages/shaping.html`, `shaping-arabic.html` (with `fonts/cursive.ttf`) and
  `shaping-kern.html` (with `fonts/serif-gpos.ttf`, kerned by GPOS alone), each held to
  Chromium: their boxes (33, 21 and 15 of them) and their regions pixel by pixel (33, 21 and
  15); every page's boxes (1,849 of 1,849) and regions (1,170 of 1,170) within the gates; 31
  pages' golden drawings moved, 25 nearer Chromium's screenshot and 6 by a quarter pixel
  where other differences hold them off it; `tests/exec/shaping` (valgrind clean);
  `tests/exec/layout_boxes`, each text fragment's glyphs against its text shaped alone in its
  direction, a right-to-left paragraph before left-to-right ones of as many pieces. Its cost
  (`docs/performance.md`): the large page's layout 15.0 ms before, 53.3 ms after, against
  Chromium's 202.2 ms; paint unchanged.
- **12y Network's rest** (`src/net/net.c`, `src/net/dict.c` and `dict.h`, `src/net/zstd.c` and `src/paint/brotli.c`
  over a dictionary, `contracts/net.pl` 0.5.0; the Encoding standard's encoders in `src/html/encoding.c` and
  `src/html/encode.h`, the URL parser's encoding argument in `src/net/url.c`, the sites that resolve a URL in
  `src/css/css.c`, `src/layout/layout.c`, `src/script/` and `src/shell/`, a sheet's encoding in `contracts/css.pl`),
  each measured in Chromium first:
  - HTTP/2's pooling by IP (SpdySessionPool's aliases): a connection made directly carries another host that resolves
    to its address and port and that its certificate covers, a name or an address alike, none through a proxy; a 421
    asked again on the host's own connection, a second its answer; localhost and `*.localhost` resolved as Chromium
    resolves them (::1, then 127.0.0.1);
  - TLS sessions resumed as SSLClientSessionCache keeps them: by host and port, two a server, a TLS 1.3 ticket used
    once, a TLS 1.2 session again and again; a connection closed with its shutdown sent, so that OpenSSL keeps its
    session good;
  - the waits Chromium's: a connect four minutes (its source's), a proxy's tunnel and a TLS handshake 30 s each, an
    answer as long as it takes (measured at 150 s), each capped by `AMB_NET_TIMEOUT` for tests;
  - Compression Dictionary Transport (RFC 9842): Use-As-Dictionary read as RFC 9651's structured field, a response
    kept where Chromium keeps one (potentially trustworthy, readable by its page, a pattern of its own origin, fresh),
    the longest match offered as Available-Dictionary and Dictionary-ID with dcb and dcz, a body checked against the
    dictionary's SHA-256 and decoded over it, the dictionaries kept in the profile for later runs (the system's
    libbrotli 1.1.0 has a dictionary API and libzstd no headers: the decoders are the module's own);
  - a URL's query in its page's legacy encoding (the URL standard's encoding argument): an element's, a background's,
    a frame's, an XMLHttpRequest's, a navigation's, a form's action and window.open's in the document's, fetch()'s
    and new URL's in UTF-8, a fetched sheet's in its own (its charset, @charset, its importing sheet's), the sheet now
    decoded from it, an imported sheet fetched once;
  - `<picture>`: the source an img takes gives it its width and height (Blink's
    CollectExtraStyleForPresentationAttribute);
  - images chosen in the profile's viewport, at the device pixel ratio its zoom makes (the first density at it or
    past it, else the greatest: measured at 1, 2 and 2.5), its font size for sizes' em, its scheme and reduced motion
    for a source's media; a density-corrected size laid out unrounded.

  Gate: `tests/integ/net-h2.sh`: 12 connections over 2 visits, connection by connection (`tests/net/pool.chromium`);
  12 hosts' resumed counts (`tests/net/res.chromium`); 17 requests' dictionary fields and the pages' scripts' results
  (`tests/net/dict.chromium`); an answer after 11 s waited for, a handshake given up after 30 s, each cut short by
  `AMB_NET_TIMEOUT`; `tests/exec/net_dict` (SHA-256's known answers, the field and the patterns as measured, 30 vectors
  of `tools/gen-dict-vectors.py` decoded, 1,200 broken ones decoded or refused, valgrind clean); `tests/integ/net.sh`:
  36 requests of two legacy pages, target by target (`tests/net/query.chromium`); `tests/integ/picture.sh`: 9 of 9
  sources' dimensions (`tests/net/picture-dims.chromium`), 15 of 15 images under each of five profiles
  (`tests/net/env.chromium`).
- **12z Shadow trees rendered** (the flat tree in `src/dom/dom.c`, `src/dom/dom.h` and
  `contracts/dom.pl`: a host's root, each slot's assigned and manually assigned nodes, a shadow
  root's options; a sheet's tree and depth in `src/css/css.c` and `contracts/css.pl`; the flat
  tree walked in `src/layout/layout.c` and `src/a11y/a11y.c`; declarative shadow roots in
  `src/html/tree.c`, their parts fetched in `src/net/net.c`; references by id in
  `src/paint/svg.c`; slots, `slotchange` and `composedPath()` in `src/script/custom.c`;
  inheritance and the context's step in `prolog/amb/rules/`), each measured in Chromium first,
  the specs deciding where it left room:
  - the flat tree (DOM 4.2.2, CSS Scoping 1, 2.2): the DOM finds each slot's assigned nodes
    (named: a host's element and text children by their slot attribute, each to the first slot
    of its name in its tree's order; manual: those `assign()` gave, in its order, while they are
    the host's children) when a walker asks after a change (`flatten`, its revision kept on the
    document node), and keeps them as lists on the nodes; one walk (`dom_flat_first`, `_next`,
    `_parent`, `_walk`) serves every module. The cascade styles the flat tree's elements alone,
    each under its parent there (a slotted one under its slot, a shadow root's under its host;
    a host's child no slot takes has no style, as Chromium's `getComputedStyle` gives none), an
    item blockified by the box it is laid out in past a `display: contents` element (a flex
    host's slotted children are its items: a style keeps whether its children's box is a flex
    or grid container); the user agent's sheet makes a slot `display: contents`; layout lays a
    host's shadow tree out in its place and a slot's nodes (else its fallback) where it stands;
    accessibility walks it, its names from content too; the reasoner inherits through it
    (`dom_flat_parent/2` and `dom_flat_child/2` over the facts `dom_assigned_slot/2`,
    `dom_slot_first/2` and `dom_slot_next/2`);
  - style scoping: a shadow tree's style elements and links make sheets of its tree, whose rules
    match its elements alone, a combinator going up from the root's elements to the featureless
    host (`:host`, `:host()` and `:host-context()` alone match it: neither `*`, `.k` nor
    `:not(:host)`, and nothing is above it); `:host()` and `:host-context()` (the host or an
    ancestor in the flat tree, as Chromium walks them) a pseudo-class and their argument's
    specificity; `::slotted()` an element assigned to one of the tree's slots, through a slot
    assigned to a slot, a pseudo-element and its argument's; `::part()` an element of a host's
    tree by its part names or that a deeper one's `exportparts` gives them, `:host::part()` a
    tree's own parts; pseudo-elements after each. A sheet's encapsulation context, its tree's
    depth, ranks after origin and importance and before the style attribute (Cascade 5, 6.1):
    the outer winning a normal declaration (a `::part()` rule over the part's own style
    attribute), the inner an important one (`:host { color: red !important }` over the host's
    important style attribute); a tree's elements' hints and style attributes in sheets of its
    depth; `css_lost/4` names the step (`context(lost(shadow_tree(depth(1))), won(document))`);
    an SVG's `url(#id)` or `href` (an HTML box's `clip-path`, `mask` and `filter` too) names the
    element of that id in the tree of the element whose value or attribute it is, as Chromium
    looks (a `::part()` rule of the document's in the part's tree), never in a template's
    contents;
  - declarative shadow DOM (HTML 13.2.6.4.4): a template whose `shadowrootmode` is open or
    closed, in any case, in a document parsed whole, attaches its parent's shadow root when the
    parent may host one and hosts none, with `shadowrootdelegatesfocus`, `shadowrootclonable` and
    `shadowrootserializable`; the template is pushed alone, the root its contents, and is never in
    the document; a second one, one of a mode no one knows and `innerHTML`'s are templates as any
    other; the loader fetches a page's parts in shadow-including order, a declarative tree's
    links and images among them;
  - scripts: `attachShadow()`'s `delegatesFocus`, `slotAssignment` (a value it does not know
    refused as Chromium refuses it), `clonable` (a host's clone, deep or not, clones its root) and
    `serializable`, read back; `assign()` and its refusal of a value no Element or Text;
    `slotchange`: each change of a slot's assigned nodes, looked for at the end of each call into
    the host, signals the slot once (a node's slot attribute changed, its old slot before its
    new), its event fired after the observers' callbacks; `composedPath()` hiding a closed tree's
    nodes from a listener outside it (DOM 2.9), a nested open tree's too; `appendChild` and
    `insertBefore` into a shadow root (refused before).

  Gate, each page held to Chromium: `tests/pages/shadowvals.html` (computed values, 78 of 78,
  from 9: `tools/bench/cssref.js --shadow`, which reads the open trees' elements too),
  `shadow-layout.html` (boxes 45 of 45, from 0; regions 32 of 32, from 0:
  `tools/bench/boxes.js --shadow`), `shadow-dsd.html` (boxes 29 of 29, from 0; regions 19 of 19,
  from 0), `shadow-svg.html` (regions 19 of 19, from 10; five of them the document's
  definitions', of no size), `shadow-slots.html` (its console, 54 lines, Chromium's line for
  line, from 1 of them: the first script stopped at a declarative root's absence) and
  `a11y-shadow.html` (its accessibility tree, 12 lines, from 3; `tools/bench/axtree.js` reading
  the shadow trees' ids);
  the reasoner's flat tree and a root's options (`tests/integ/script-custom.sh`); every other
  page's boxes, regions, values, consoles and trees as they were; the new pages render, and their
  scripts run, valgrind clean. Its cost (`docs/performance.md`; callgrind, and `ambitious bench`
  against main's build): the large page's cascade 4.7% more instructions (55.5M to 58.1M; 6.4 ms
  and 6.6 ms), its accessibility tree 4.9% (10.7M to 11.2M), its layout none (488.9M to 485.9M),
  the smaller pages' cascades within 0.4%; the reasoner's `advise` over the large page 4%
  (1,024 ms to 1,069 ms), the flat tree's parent asked first as the DOM's in a document without
  shadow roots.
- **12aa Writing modes** (`src/layout/layout.c`: each box laid out in its writing mode's frame; the box field wm and
  the fragment fields orient and vref in `contracts/layout.pl`; writing-mode, text-orientation,
  text-combine-upright and CSS Logical 1's flow-relative properties in `src/css/css.c`, `src/css/css.h` and
  `contracts/css.pl`, their computed values in `prolog/amb/rules/css.pl`; vertical runs shaped in
  `src/paint/font.c` and `src/paint/shape.c`, UAX #50's Vertical_Orientation in `src/paint/shape_data.h` from
  `tools/gen-shape.pl`; vertical lines drawn in `src/paint/paint.c`), each measured in Chromium first:
  - `writing-mode` (horizontal-tb, vertical-rl, vertical-lr, sideways-rl, sideways-lr; SVG 1.1's tb, tb-rl, lr,
    lr-tb, rl and rl-tb and `-webkit-writing-mode` computed as Chromium computes them): a box is laid out in its
    mode's frame, as a horizontal box is with its axes turned -- its style's edges and sizes read turned (a vertical
    box's height its inline size, its right margin vertical-rl's block-start one), its boxes, lines and fragments
    turned back once laid out -- so that its lines stack along the block axis (right to left, or left to right),
    each a column of text; percentages are taken of the right axis, margins collapse along the block axis, a float's
    left and right are a vertical line's top and bottom; vertical-lr's lines, whose over side is their right, have
    what they hold mirrored in them. A box whose writing mode is not its parent's makes a formatting context of its
    own (3.1): laid out in its own frame, then set in its parent's, its edges turned. An orthogonal one's available
    inline size is its parent's definite block size, else the viewport's (7.3, as Chromium has it), a percentage of
    its inline size taken of that too; its auto inline size fits its content in it; its auto margins along its
    parent's inline axis share what is left; its min- and max-content contributions to its parent are its block size
    laid out; an inline-block of the other axis is laid out before its line, its baseline its margin box's bottom (in
    a vertical line, whose baseline is the central one, its middle), an inline element of another mode an inline-block
    (Blink's StyleAdjuster); a positioned box's offsets are read in its containing block's frame. The root's writing
    mode -- its body's when it has one (8: the principal writing mode, propagated as Chromium does) -- is the initial
    containing block's: a vertical-rl page set from the viewport's right edge, its inline size the viewport's height.
    The user agent's sheet's margins and paddings are flow-relative, as Chromium's html.css has them;
  - text in vertical lines: their dominant baseline the central one (a font's height halved, the descent's half
    floored, as Blink's FontMetrics has it), the alphabetic one under the sideways modes; text-orientation (mixed,
    upright, sideways; sideways-right and vertical-right Chromium's other names): in mixed each grapheme upright or
    turned as its first code point's Vertical_Orientation has it (UAX #50: U, Tu and Tr upright; perl's Unicode::UCD
    carries the property, which tools/gen-shape.pl writes into shape_data.h). Upright runs are shaped top to bottom as
    HarfBuzz shapes them for Blink: the common features and vert (found under any script), or, for a font with no vert,
    Unicode's vertical presentation forms the font has (hb_vert_char_for: WenQuanYi Zen Hei's brackets); each glyph
    advancing by its vmtx advance (WenQuanYi's ideographs by 0, as in Chromium; a mark by none, as HarfBuzz has it), or
    by the font's height where the font has none, from its vertical origin (VORG's; vmtx's top side bearing above the
    glyph's top, that top rounded up to a whole px as Blink's glyph bounds are; or the ascent); turned runs are shaped
    as a horizontal line's;
  - `text-combine-upright: all` in vertical-rl and vertical-lr (whatever the text's orientation; not in the sideways
    modes, as Chromium has it): each text node one piece an em down its line, its white space at its ends dropped, no
    break between it and the letters about it, its run shaped alone as a horizontal one, its box where its text would
    be (the font's height across the line); paint sets its text across the line, centred, or squeezed across into 1.1em
    (an em under an underline or overline) when it is wider, as Blink's LayoutTextCombine does (its scale_x; the
    machine's fonts have none of the width variants it tries first), on the baseline Blink's line of an em gives it,
    the line's decorations running along it;
  - paint draws a vertical line's turned glyphs a quarter turned (clockwise; sideways-lr's anticlockwise) on its
    alphabetic baseline, Skia's subpixel axis along the line; upright ones centred on its central baseline (half the
    font's unrounded height below the line's over edge, Blink's FixedAscent); each line's text set from its first text
    fragment's start (or that of the decorated inline box it is in) snapped to a whole pixel, as Chromium sets it; its
    text-shadows, a turned glyph's offset turned with it, an upright or combined one's as it is (measured); an
    underline and an overline outside the text's under and over edges, a sideways line's turned with its glyphs; an
    inline box's decorations along the line;
  - CSS Logical 1: the flow-relative margins, paddings, borders (their widths, styles and colours; the shorthands of an
    axis and of a side), insets, sizes (inline-size, block-size, their minimums and maximums) and corners' radii, and
    Chromium's old `-webkit-` names of them, kept as declared and taken by the cascade for the physical property the
    element's writing mode and direction make each, in its place in the cascade's order among that property's
    declarations (the writing mode and direction the element inherits, or, when it sets its own, those); float and
    clear's inline-start and inline-end by their containing block's direction; getComputedStyle and the reasoner's
    css_computed/4 give a flow-relative property its physical one's value.

  Gate: `tests/pages/wm-blocks.html` (boxes 30 of 30, from 1 before; regions 30 of 30, from 3), `wm-root.html` (12 of
  12, from 0; regions 12 of 12, from 0), `wm-text.html` (15 of 15, from 0; regions 15 of 15, from 8),
  `wm-logical.html` (42 of 42, from 0), `wm-flex.html` (flex, grid and a table in vertical modes: 30 of 30, from 0;
  regions 30 of 30, from 0), `wm-ortho.html` (32 of 32, from 0; regions 32 of 32, from 2), `wm-combine.html` (combined
  text: 29 of 29, from 0, and 16 with writing modes but not combined text; regions 29 of 29, from 2 and 14),
  `wm-shadow.html` (text shadows in vertical lines: 9 of 9, from 0; regions 9 of 9, from 2, and 0 with writing modes
  but no vertical shadows) and `wmvals.html` (computed values 126 of 126, from 25), each held to Chromium; every
  earlier page's boxes, regions and values as they were, and its drawing byte for byte (180 renders); the new pages
  render valgrind clean, their leaks checked. Its cost (`docs/performance.md`): on horizontal pages, none past the
  timings' noise (the large page's layout 67.5 ms before, 68.1 after; news.html's 0.54 and 0.45) -- by callgrind, the
  large page's layout 485.7 million instructions before, 487.8 after (+0.4%), its paint +0.3% and its cascade +0.3%:
  the box and fragment records no bigger (the new fields in their padding), a horizontal run shaped, measured and
  packed on its old paths (a vertical run in loops of its own), an upright run's glyphs set apart after its shaping.
- **12ab SVG's rest** (`src/paint/svg.c`; `lighting-color` and `color-interpolation` in `contracts/css.pl`,
  `src/css/css.c` and `prolog/amb/rules/css.pl`; an feImage's picture fetched by `src/net/net.c`), each measured in
  Chromium first, Skia's and Blink's sources deciding where the measurements left room:
  - the filter primitives Skia draws for Chromium: feTurbulence as SkPerlinNoiseShader makes it (the spec's lattice
    and gradients, kept in sixteen bits; each device px's centre mapped into the filter's user space and half a unit
    on; a seed truncated, the stitched tile the subregion's size from the space's origin, a negative frequency 0),
    turbulence and fractalNoise matched value for value; feMorphology (radii mapped to device px and rounded, a
    negative one none, outside the image transparent); feConvolveMatrix (the kernel turned about its target, the
    divisor, the bias added to premultiplied colours or, preserving alpha, to unpremultiplied ones, the edge modes
    about the subregion, an invalid order, kernel, target or divisor transparent); feDisplacementMap (its map
    unpremultiplied, the scale horizontal alone under objectBoundingBox as Blink takes it, the nearest px);
    feTile (the px inside its input's subregion, from where they are; feTile's own subregion the region, as Blink
    resets it); feImage (an element drawn as a use draws it, moved to the subregion's corner as Blink moves it; a
    picture the loader fetches, a PNG or an SVG document placed by preserveAspectRatio from its natural size, in
    sRGB); feDiffuseLighting and feSpecularLighting with fePointLight, feSpotLight (its cone's edge smoothed as
    Skia's) and feDistantLight, surfaceScale, the constants, specularExponent and lighting-color (a property now),
    Sobel's kernels with the bounds' edge px repeated and each px lit at its centre, as Skia's lighting filter;
  - a mask's content painted in linearRGB element by element where its `color-interpolation` (inherited, a property
    now) says so, as Chromium paints it (measured: an element's own value counts, the mask's inherited);
  - textPath's `path` attribute (over its href; its href a path element's alone, another shape drawing nothing,
    as Blink's LayoutSVGTextPath takes it), and a path's `pathLength` scaling a stroke's dashes and a textPath's
    startOffset (not its percentages; 0 a solid stroke, a negative one none);
  - SVG text shaped (`src/paint/shape.c`): runs split where Blink splits SVG text's items (an absolutely placed
    character, a textPath's edge) and at a change of face, size, letter-spacing or direction; ligatures, kerning
    across tspans, marks and Arabic's joining; a cluster's glyphs drawn by the character it begins at, its later
    characters (a ligature's, marks) with no place of their own (their dx moving the pen, their rotate none);
    textLength spread between typographic characters; a right-to-left script's run set in its visual order;
  - an `<image>` whose picture fails to load or decode drawn as Blink's broken image (its own 14 x 16 px picture,
    measured), by preserveAspectRatio as a raster is (none for an auto width or height, or under
    preserveAspectRatio none); an SVG document drawn as an image draws its image elements' and feImages' data:
    URLs (rasters and SVG documents) and fetches nothing else, not even a broken image;
  - measured and left as Chromium has them: textPath's side, method and spacing, a filter's href and
    feGaussianBlur's edgeMode, none of which Chromium reads; `vector-effect`'s values but none and
    non-scaling-stroke, which its parser refuses, now refused by the cascade too.

  Gate: `tests/pages/svg-fe.html` (75 regions), `svg-light.html` (35), `svg-rest.html` (53), `svg-shaped.html`
  (18), `svg-broken.html` (17, with `svg-inner.svg` and `svg-inner2.svg` drawn as images) and, zoomed 1.5,
  `svgfe-zoom.html` (26), each held to Chromium's screenshot region by region (`tests/integ/paintref.sh`): all
  agree, from 41, 22, 36, 4, 4 and 15; every earlier page's regions as they were (SVG text's pages too, now
  shaped), and no earlier golden render moved; `svg-restvals.html`'s computed values of lighting-color,
  color-interpolation and vector-effect (19 of 19, from 3; `tests/integ/cssref.sh`); `tests/exec/svg_render`
  (the primitives' scenes and drawings, a page of every new attribute, and a hostile document of them past every
  bound; valgrind clean).

  Cost (`docs/performance.md`): a page without them as before (news.html's render 213.94M instructions, then
  213.95M: the cascade 0.2% more for the two properties every style holds); SVG text's scenes shaped,
  svg-text.html's layout 21.3M instructions, then 23.7M, svg-textpath.html's 33.5M, then 34.5M. Each primitive
  over an 800 x 600 element, paint (`ambitious bench`, the medians of three rounds of five runs): feTurbulence
  (4 octaves) 130 ms, feMorphology 80, feConvolveMatrix (5 x 5) 75, feDisplacementMap over a turbulence 99,
  feTile 60, feImage 36, feSpecularLighting 109, against feGaussianBlur's 90 and the element unfiltered 19. The
  colour conversions every filter makes (sRGB to linearRGB and back, a power a channel) are now looked up in a
  table of every eight-bit colour at every alpha, made once a process: feGaussianBlur's element was 143 ms,
  svg-filter.html's paint 34.9 ms, then 26.4; every page's pixels as they were (186 renders, byte for byte).
- **12aj The script engine's Unicode at 17.0** (`tools/gen-unicode.py`, which replaces `tools/gen-unicode.pl` and
  reads the Unicode Character Database's own files, `https://www.unicode.org/Public/17.0.0/`'s, kept out of the
  repository; `src/js/unicode.h` and `src/js/normalize.h`, which it writes; the final sigma in `src/js/builtins.c`;
  the lexer's names and white space in `src/js/compile.c`; a group's name, the first-character filter and back
  references in `src/js/regexp.c`), each line held to node 22 (V8 12.4 over ICU 78, Unicode 17.0):
  - the generator reads UnicodeData.txt, Scripts.txt, ScriptExtensions.txt, the property and value aliases,
    PropList.txt, the derived properties, CaseFolding.txt, SpecialCasing.txt and emoji-data.txt, and writes the
    headers in their layout. Given the 15.0 files it writes perl's Unicode::UCD's headers again but for four
    aliases perl capitalizes (`Cntrl`, `Digit`, `Punct`, `Space`, which V8 refuses for the database's `cntrl`,
    `digit`, `punct`, `space`) and the places of the four properties below the engine reads besides `\p`;
  - every property ECMA-262's tables 67 to 70 name at 17.0: 38 general categories, 175 scripts and their
    extensions (16.0's Garay, Gurung_Khema, Kirat_Rai, Ol_Onal, Sunuwar, Todhri and Tulu_Tigalari, 17.0's
    Beria_Erfe, Sidetic, Tai_Yo and Tolong_Siki, by their short names too), 53 binary properties, the
    properties of strings (Emoji 17.0 already); Katakana_Or_Hiragana, no code point's script, and Chisoi, not
    yet encoded, refused as V8 refuses them;
  - case at 17.0: the mappings (Garay's, Beria Erfe's, Latin's new capitals, Cyrillic's TJE) and simple case
    folding's new pairs (U+1FD3 and U+0390, U+1FE3 and U+03B0, U+FB05 and U+FB06); toLowerCase's final sigma
    from its context as ICU reads it, code point by code point, a Case_Ignorable character skipped and a Cased
    one deciding (before, a code unit on either side, cased when it had a mapping); with `u`, a back reference
    compares code points (a letter beyond the BMP, Deseret's to Adlam's, matched no other case of itself) and
    `[a-z]` takes U+017F and U+212A, which the first-character filter had dropped;
  - normalization at 17.0: the new decompositions and the 20 new primary composites (Todhri's, Tulu-Tigalari's,
    Gurung Khema's and Kirat Rai's, two of whose vowel signs, both starters, join);
  - identifiers by ID_Start and ID_Continue (and ZWNJ, ZWJ) at 17.0, escaped or not, in the lexer and in a
    group's name (a surrogate pair one code point there without `u` too), V8's "Invalid or unexpected token" for
    a character no token begins with; an escape beyond the BMP (`\u{1D49C}`) a code point whole; every space
    separator white space (before, U+1680, U+2000 to U+200A, U+202F, U+205F and U+3000 were none, and one at a
    token's start was read as an empty name again and again, without end); StringToBigInt trims every
    StrWhiteSpaceChar from its end too (ASCII's, U+00A0 and U+FEFF alone before);
  - what needs no table of its own: `\s`, `trim` and the lexer's white space (Zs, unchanged since 6.3), `\w`
    with `i` and `u` (U+017F and U+212A still all that fold into it), `isWellFormed`, Intl.Segmenter's breaks
    (`tools/gen-intl.py`'s, at 17.0 already), the currency symbols' spacing (Python's 15.1 categories, where no
    symbol of CLDR's is 16.0's or 17.0's). Layout's and paint's tables (`tools/gen-bidi.pl`,
    `tools/gen-shape.pl`) read perl's 15.0 still: other packages'.

  Gate, node's output line for line: `tests/js/uniprops.js` (961 lines: each property's members over every code
  point, their count, ranges and hash, with `i` and with `v`; each name and alias V8 takes, and 162 names and
  spellings it refuses, the properties of strings but with `v`; 231 lines differed before), `unicase.js` (274: every
  code point's upper and lower case, the final sigma's context around every code point, every orbit under `i`, `iu`
  and `iv`, back references, ranges closed under case, `\w` and `\b`; 88 differed), `uniident.js` (98: every code
  point of the BMP and every assigned one beyond it tried as a name's first and later character and as white space,
  by the lexer and by a group's name; every ID_Start and ID_Continue character at once; white space where a string
  is read as a number, a BigInt, a date or JSON, or trimmed; the old lexer never finished it) and `normalize.js` (84
  lines, from 79: the 16.0 and 17.0 ranges no longer left out, its NFD, NFKC and NFKD lines node's now, and every
  decomposition composed again).

  Cost (`docs/performance.md`; callgrind's instructions of each loop, its setup's subtracted, against main's build):
  1.2M `\p{L}` tests and 40 global matches 6,486M instructions, then 6,439M; toUpperCase and toLowerCase over 30 MB
  7,139M, then 7,123M (a sigma's ASCII neighbours read without a lookup, `cp_at` kept inline in the loop);
  normalize's four forms 9,445M, then 9,470M (+0.3%); eight compiles of a 2 MB script 2,994M, then 3,239M (+8.2%:
  half of them with names beyond ASCII, each such character looked up), its ASCII four 1,500M, then 1,524M (+1.6%).
  The tables: `unicode.h` 505 KB, then 523 KB; `normalize.h` 183 KB, then 186 KB. The js stage 39 s longer (the new
  pages 18.6, 9.6 and 8.6 s, normalize.js 3.1 s from 2.0), no page's peak resident size past 300 MB: their loops run
  a timer at a time, the collector between them.
- **12af Scripts' rest** (`src/html/forms.c` and `forms.h`, the form controls' one account, which the parser, the
  scripts, the cascade, layout and accessibility share; an input's checkedness a node field and an operation of
  `contracts/dom.pl`, read by `src/dom/dom.h`'s `dom_checkedness`; a document's copy in `src/dom/dom.c`;
  `src/script/input.c`, `src/script/custom.c`, `src/script/script.c` and `src/script/view.c`; the global's
  prototype in `src/js/builtins.c`), each measured in Chromium 153 first:
  - constraint validation (HTML 4.10.20): each listed element's `validity` (a live ValidityState of the eleven
    flags), `willValidate`, `validationMessage` in Chromium's English (an e-mail's seven texts, dates and times as
    en-US writes them, a step's nearest values), `setCustomValidity`, `checkValidity()` and `reportValidity()`, a
    form's too; `invalid` as Chromium fires it, a report's focus (rendered and visible) and Chromium's console
    error for each control that cannot take it; too long and too short only once the user's edit changed the
    value (typing kept to maxlength, a number field to a number's characters, else badInput); accessibility's
    validity the same flags, its own copy gone;
  - checkedness the DOM's state: the checked IDL attribute and its dirty flag, defaultChecked, a click and a
    cancelled one, radio groups (an insertion's, a name's, type's or form's change, the parse's last checked one),
    a reset, a clone; the cascade's `:checked`, layout's box, accessibility and a form's entries reading it;
  - beforeunload that cancels (preventDefault, returnValue, a handler's return value), Chromium's console error
    without a user's gesture, the navigation going on as Chromium's does once its dialog is accepted, the
    question a fact (`script_navigation_asked/1`);
  - module scripts a script inserts run, inline or external, each in a task of its own (an inserted import map
    merged; an external one's error event and no console line, as Chromium 153's); over `file:`, the refused
    modules' console lines in the order Chromium's preload scanner asks for them;
  - a user's click's coordinates where the pointer was as it began, whatever its listeners move: the document
    copied a buffer at a time before the first change after the click began, that copy laid out only when a
    coordinate is read after a change; an event's offsets from its target's box when first read, then kept; a
    release found again once a press's listener changed the page, the boundary events first when the pointer
    is over another element, the click at the press's and the release's nearest common ancestor; a script's
    `click()` during a user's click without a position;
  - customized built-in elements (`extends`, `is=`, `createElement`'s `is`, a class's `new` and its checks, the
    `is` value serialized) over the HTML element interfaces (69 constructors and Chromium's prototype chain, made
    when a script first names one), and form-associated custom elements (`attachInternals`, ElementInternals'
    form value, validity and `CustomStateSet`, a form's elements, entries, validation and reset, the form
    callbacks);
  - a form sent in a legacy encoding through the Encoding standard's encoders (Shift_JIS, EUC-KR, GBK, gb18030,
    EUC-JP, Big5, ISO-2022-JP, windows-1252), a character the encoding lacks as `&#N;`.

  Gate: each page's console against Chromium's, line for line: `tests/pages/validity.html` (123 lines),
  `checked.html` (36), `click-point.html` (25), `unload.html` (63, ten ways), `form-sjis.html`, `form-euckr.html`
  and `form-gbk.html` (36), `modules-inserted.html` (17) and `modules.html` over file: (21), `custom-forms.html`
  (44) (`tests/integ/script-input.sh`, `script-modules.sh` and `script-custom.sh`); the accessibility tree's
  checked states after the clicks; every accessibility gate's output as it was.

  Cost (callgrind's instructions against the merge base): news.html's render 213.92M, as before; a page of one
  inline script 12.50M, then 12.66M (the new interfaces' prototypes and accessors made); the 2000-item page a
  script builds 250.83M, then 249.84M, and a click on it 293.01M, then 293.60M, 0.5M of it the document's copy.
  The HTML element interfaces made at once took the one-script page to 13.43M, so they are made when a script
  first names one (the global's prototype, an object the engine makes for a host, answers their names until
  then), and each element's wrapper keeps HTMLElement's prototype until then, one shape in the engine's caches.
  The copy's layout, and a release's second hit test, run only when a listener changed the page and a
  coordinate or the release's target depends on it.
- **12ac Tables as Chromium lays them out** (`src/layout/layout.c`, Blink's TablesNG in its LayoutUnits; in
  `contracts/layout.pl` the box kinds row_group and column, the box fields cap_top and cap_bottom (a table's captions
  above and below its border box, the fact `layout_captions/3`), cborders (a collapsing table's edges) and
  cell_hidden; `border-collapse`, `border-spacing` (Chromium's `-webkit-border-horizontal-spacing` and `-vertical-spacing`,
  which it sets), `empty-cells`, `table-layout` and `caption-side` in `contracts/css.pl`, `src/css/css.c` and
  `prolog/amb/rules/css.pl`; a table's border box with its captions in `prolog/amb/rules/layout.pl`; the parts'
  backgrounds and the collapsed edges drawn in `src/paint/paint.c`; Blink's IsDataTable in `src/a11y/a11y.c`), each
  measured in Chromium first, Blink's sources deciding where the measurements left room:
  - a table laid out as TablesNG lays it out, in 64ths of a px (a float's LayoutUnit truncated, MulDiv's quotient
    truncated, a remainder left to the last column or row that shares it): its parts grouped (its captions, its col and
    colgroup elements, its row groups: the first head first, the first foot last, rows directly in it an anonymous
    group); each column's constraints from the col elements' widths and the cells' min- and max-content widths, widths,
    min- and max-widths and percentages, a spanning cell's shared out among the columns it spans, a column no cell
    begins in merged; the table's width (its own, else fit-content between its grid's min- and max-content widths, at
    least its widest caption's min-content) shared out by CSS Tables 3's guesses; the rows as tall as their cells and
    heights ask, a rowspan's lack and the table's height shared out as Blink shares them; a cell's content where its
    vertical-align puts it, its row's or row group's when it has none (it had been 2px of spacing always, no captions'
    widths and one guess for the columns');
  - `border-spacing`: one length or two, horizontal then vertical, between the cells and about them inside the table's
    padding, none for a section with no rows, a spanning cell taking the spacing it crosses; the user agent's 2px; the
    `cellspacing` attribute (a dimension's digits, a percentage refused); its lengths computed in whole px, as Blink
    keeps them in shorts (a hundredth added and truncated: 2.7px is 2px, 3.99px 4px, 40,000px 0px);
  - `border-collapse: collapse` (CSS 2.1, 17.6.2; Blink's TableBorders): each edge's border hidden outright, else the
    wider, else by style (double, solid, dashed, dotted, ridge, outset, groove, inset), else the cell's over its row's,
    row group's, column's, column group's and the table's, else the cell's to the left and above; half of it in each
    cell beside it, the table's border half the widest edge on each of its sides, its padding none; the edges drawn
    after the cells' backgrounds and before their content, each joint taken by the edge that wins it (Blink's
    ComputeEdgeJoints), each edge a box side as Blink draws one (double in thirds, groove and ridge in halves of inset's
    and outset's shades, inset drawn as ridge and outset as groove, a double under 3px and a groove or ridge under 2px
    solid, dashes spaced as Blink spaces them), snapped to whole px from the table's border box;
  - `table-layout: fixed` (CSS 2.1, 17.5.2.1): a table of a width of its own takes its columns' widths from its col
    elements and its first row's cells alone, the fixed ones first, then the percentages, the rest shared evenly;
    widths past the table's scaled down to it, or up to it when no column is automatic; a table of an auto width laid
    out automatically; content wider than its column overflowing it, drawn over the next cell's background, as
    Chromium draws a table's backgrounds before its cells' content;
  - `empty-cells: hide` (separated borders alone): a cell with nothing in its flow (no text, no line, no box but one of
    display none: white space alone, or nothing) draws neither its background nor its borders, its row's, row group's
    and column's backgrounds drawn in it all the same; a no-break space, a line break or an empty box keeps it drawn;
  - `caption-side: bottom`: a table's captions laid out at its border-box width, outside its border box, above it or
    below it in the document's order on each side, their margins about them; the table's box (getBoundingClientRect's)
    holds them;
  - `col` and `colgroup`: a col's width a fixed width for its columns (its colgroup's when it has none), a colgroup with
    no cols a width for each column of its span; the span attribute (1 to 1,000, 1 for what is no number); their boxes
    across the row groups; their backgrounds drawn in the cells that begin in their columns, the colgroup's under the
    col's, a row group's and a row's over them, each placed in its part's own box (an image across the part's cells);
    the `bgcolor` attribute of col and colgroup, a colgroup's `width`;
  - accessibility: Blink's IsDataTable reads a table's border-spacing (cell spacing is both its lengths, collapsed or
    not) and its cells' empty-cells (a cell of hide makes a data table).

  Gate: `tests/pages/tables-spacing.html` (boxes 55 of 55, from 0; regions 55 of 55, from 1), `tables-collapse.html`
  (50 of 50, from 0; regions 50 of 50, from 0), `tables-fixed.html` (42 of 42, from 0; regions 42 of 42, from 1),
  `tables-empty.html` (30 of 30, from 0; regions 30 of 30, from 0), `tables-caption.html` (30 of 30, from 4; regions 30
  of 30, from 10) and `tables-cols.html` (53 of 53, from 1; regions 53 of 53, from 0), each held to Chromium's boxes
  (`tests/integ/boxes.sh`) and drawing (`tests/integ/paintref.sh`); `tablevals.html`'s computed values (50 of 50, from
  0; `tests/integ/cssref.sh`); `a11y-tables.html`'s tree (35 lines, Chromium's line for line, from 32: six tables more,
  of spacing and empty cells; `tests/integ/a11y-chromium.sh`); every other page's boxes, regions, values and trees as
  they were; the golden renders that moved (layout, sizing, a11y, a11y-names, quirks-limited, quirks-margins,
  quirks-tables) moved nearer Chromium's screenshots, 89% to 97% of their changed pixels; the new pages render
  valgrind clean.

  Cost (`docs/performance.md`; callgrind's instructions, `ambitious render`, against main's build): a page without
  tables as before but for the cascade's six values more a style (text.html's cascade 4.14M, then 4.19M; flex.html's
  6.14M, then 6.23M), its layout and paint within 0.2%; the large page's 200 tables (2,400 cells) laid out in 67.6M
  instructions, from 66.4M, its layout 493.6M, from 490.3M (+0.7%), its paint 155.1M, from 155.2M; its layout's time
  (`ambitious bench`, the medians of five rounds of five runs, on a shared machine) 66.4 ms, from 69.3, within the
  machine's noise.
- **12ao Intl's time zones by IANA name** (`tools/gen-tz.py`, new, which compiles the IANA database's source,
  tzdata 2026e from `https://data.iana.org/time-zones/`, as ICU compiles it, into `src/js/tz_data.c` and
  `tz_data.h`; `tools/gen-intl.py`'s CLDR 48.2 zones, metazones and names into `src/js/intl_tz.c` and
  `intl_tz.h`, a unit of their own (REPORT, finding 42), `intl_data.c` as it was; the zones, their offsets and
  their names in `src/js/intl.c`), each line held to node 22 (V8 12.4 over ICU 78.3, tzdata 2026e):
  - the zones as ICU's zoneinfo64 has them: each file in rearguard form (the database's own `ziguard.awk`: no
    negative DST, Ireland's winter its standard time, Morocco's Ramadan the standard one), no backzone (Oslo
    is Berlin before 1970), ICU's icuzones beside (Etc/Unknown, the SystemV zones, Java's three-letter names,
    US/Pacific-New, Canada/East-Saskatchewan); compiled by zic's rules (outzone's and writezone's, ported),
    each type's standard offset and DST amount kept, as ICU's zic keeps them; ICU's final rule (two rules to
    `max` in a zone's last line, from the year after the first in which both apply after the line's
    others) as SimpleTimeZone reads it; tz2icu's metazone patches (Vancouver's, Edmonton's, Inuvik's and
    Winnipeg's daylight time from November 2026 kept as daylight time on their standard offsets). 639
    names, 359 zones, 17,971 transitions, every one from LMT on (New York's -4:56:02 until 1883), 111 final
    rules; every zone, link and final rule ICU's own (`gen-tz.py --check` against icu-data's 2026e
    `zoneinfo64.txt`);
  - names: V8's UTC (UTC, GMT, Etc/UTC, Etc/GMT, GMT0, GMT+0, GMT-0), then any of ICU's names in any case
    (`america/new_york`, `EST5EDT`, `systemv/ast4adt`); canonical as ICU's getCanonicalCLDRID has it: CLDR's
    type, else its alias's, else the zone's (Asia/Kolkata is Asia/Calcutta, US/Pacific America/Los_Angeles,
    IST Asia/Calcutta, EAT Africa/Nairobi, EST America/Panama; EST5EDT and its like their own, as ICU's
    timezoneTypes keeps the types CLDR deprecated); Etc/Unknown and Factory refused with V8's RangeError;
    `Intl.supportedValuesOf`, new: the 418 zones of a country by name (and ICU's calendars, collations and
    ISO currencies, the numbering systems with digits, the sanctioned units);
  - an instant's offsets from the zone's transitions (a binary search), or from its final rule
    (SimpleTimeZone's compareToRule, ported) in the years it holds; the fields at offsets of seconds;
  - timeZoneName as ICU's TimeZoneFormat writes it: the specific name, the zone's own (London's British
    Summer Time), else its metazone's at the date (CLDR's periods from 1970, as ICU reads them; Casablanca's
    and El Aaiun's Europe_Western again from 2026-09-20, ICU's update's), else the localized GMT format (its
    seconds where the offset has them); the generic name (TZGNCore): the zone's own, else its metazone's (its
    standard name where the zone keeps no DST within 184 days of the date and that is not the generic one;
    its partial location, "Mountain Time (Canada)", where the metazone's zone in the locale's region keeps
    other offsets at that wall time), else the location format (the region format of the country's name
    where the zone is its only one or its primary one, else of the exemplar city: "New York (Ortszeit)");
    each of the 29 languages' and their regions' names the records that differ from their parent's (en-001's
    and en-GB's without US abbreviations, en-AU's AEST, en-IN's IST).

  Gate, node's output line for line: `tests/js/intl-tz-zones.js` (1,121 lines: each of ICU's 639 names in
  four cases, 36 names refused, supportedValuesOf's six keys, each of the 418 zones in winter, in summer and at
  its last change of offset before November 2026, found by bisecting its own fields to the second),
  `intl-tz-names.js` (4,538: the six styles in the 29 languages and 36 of their regions, 113 zones, in winter
  and in summer, at 18 dates from 1890 to 2100 at metazones' and rules' changes; the location format of 24
  zones in each language; the names in the styles' patterns), `intl-tz-format.js` (1,055: 70 changes of 40
  zones in 2025 and the years zones changed, each by quarter or half hours in two locales with
  formatToParts; the hour repeated and the one skipped; years -271821 to 275760 in 16 zones; formatRange and
  formatRangeToParts across changes; Date's toLocale*String in 14 locales; the 16 style pairs and four hour
  cycles in 14). The other Intl pages as they were. Beyond the gate, every country's zone in the 29
  languages (30 codes, nb and no both), the six styles at six dates (451,440 names), 185 regional locales',
  every ICU name's in three languages, formatRange about the 783 changes of 2024 to 2026 in four, and 20,000
  random names and times, matched node; the new pages run valgrind clean.

  Cost (`docs/performance.md`; callgrind's instructions a format() call, 100,000 an hour apart from 2024,
  against main's build): UTC 13,948 before, 13,968 after (+0.1%); a named zone 14,289 (Asia/Kolkata, its
  transitions searched) to 14,610 (Australia/Lord_Howe, its final rule's), +2.4% to +4.7%; timeZoneName short
  in UTC 14,932, then 15,010, in New York 16,964 ("EST"); longGeneric in New York 19,656, in Phoenix 21,491
  (standard all around), in Edmonton 25,739 (Denver's offsets compared); the location format 22,411 ("New York
  (Ortszeit)"). The tables: `tz_data.c` 125 KB (32,043 words), `intl_tz.c` 573 KB; the binary 719 KB larger
  (12,117,480 bytes, then 12,853,904: the tables, 17 KB of code, the 2 KB a process's map of CLDR's zones to
  the database's takes once a golden zone is asked for). Their units build in 11 s (`intl_tz.c`, 375 MB) and
  2 s (`tz_data.c`); `intl.c`'s own build, 245 s before and 251 s after on the loaded machine, is near the
  Makefile's 300 s cap, which one build under a heavier load passed.
- **12ai Line breaking** (`src/layout/linebreak.c` and `linebreak.h`, over `linebreak_data.h`, which
  `tools/gen-linebreak.py` writes from the UCD of Unicode 17, the version Chromium 153's ICU 78 carries; the break
  opportunities taken in `src/layout/layout.c`'s pieces, lines and min- and max-content widths; `word-break`,
  `line-break` and `overflow-wrap` in `contracts/css.pl`, `src/css/css.c` and `prolog/amb/rules/css.pl`; English's
  hyphenation patterns in `src/layout/hyph_data.h`, which `tools/gen-hyph.py` writes from Android's), each measured
  in Chromium first, ICU's rules and Blink's `text_break_iterator.cc`, `line_breaker.cc` and
  `shaping_line_breaker.cc` deciding where the measurements left room:
  - UAX #14 as Chromium's ICU 78 breaks: the line_normal rules (Chromium's default), line (strict), line_loose,
    line_normal_cj and line_loose_cj, each code point's class from the UCD (LB1's resolutions, the tailorings'
    sets), ICU's readings of LB20a and LB25; held to an oracle that runs Chromium's own line*.brk (from its
    icudtl.dat) through ICU 4C, itself held to Chromium's lines on 35,000 strings in 18 configurations: no
    difference on 300,000 random strings, the UCD's LineBreakTest and every pair of Latin-1, in each rule set;
  - Blink's iterator over them (LazyLineBreakIterator::NextBreakablePosition): no break before a space and one
    after a run of them; between two characters of Latin-1 its fast table (ICU's answer for the pair alone, ASCII's
    rows and columns as LineBreakData::FillAscii sets them, a hyphen before a digit breakable after a letter or a
    digit alone); word-break: break-all's table of classes (and line-break: loose's break before U+2010 and
    U+2013) and keep-all's rule; the soft hyphen no break under hyphens: none; a line's positions each on its own,
    the min-content width's a scan from each break with ICU's text begun again there (HandleTextForFastMinContent);
    a break inside a cluster HarfBuzz shapes as one taken at its end;
  - the rules each style breaks by, as LayoutLocale picks them: no language, Chromium's default whatever
    line-break says; Japanese's and Korean's auto line_normal, Chinese's line_normal_cj; strict line (Korean's
    line_normal: its line_cj is missing), loose line_loose or the _cj one; `line-break: anywhere` a break at every
    grapheme (UAX #29 of Unicode 17);
  - `word-break`: break-all, keep-all, break-word (normal with overflow-wrap: anywhere), auto-phrase (as normal);
    `overflow-wrap`: anywhere and break-word, a word too wide for its line cut after the most graphemes that fit,
    one at least, anywhere lowering the min-content width and break-word not; a line's room to fit within a
    LayoutUnit (AvailableWidthToFit);
  - the soft hyphen a break that shows a hyphen, shaped alone after the line's text, where a line breaks there,
    the line broken at the opportunity before when the hyphen does not fit (Blink's retry with less room); its
    hyphen in the min-content width;
  - `hyphens: auto` as Chromium hyphenates English: the patterns of Android's en-US and en-GB (the files Chromium's
    hyph-en-us.hyb and hyph-en-gb.hyb are made from: each hyb read by minikin's algorithm and the files by Liang's
    agree on 33,893 words), minikin's limits (two letters before a hyphen, three after, 5 to 62 letters), the
    language mapped as HyphenationMinikin::MapLocale maps it (en, en-US and the US's territories American, every
    other English British), no capitalized word hyphenated, nor the paragraph's last word after a line's first,
    the rest of a word a line begins in hyphenated as a word of its own, the first point taken where none fits,
    the punctuation and quotation marks about a word left out of it (WordToHyphenate); the min-content width of each
    word's parts (AddHyphenated);
  - ideographic spaces hanging at a line's end; CJK punctuation at a line's ends as Chromium 153 sets it by
    default (measured: with the machine's CJK face, no bracket trimmed);
  - `word-break`, `line-break` and `overflow-wrap` properties (inherited; `word-wrap`, `-epub-word-break` and
    `-webkit-line-break` their aliases), their values Chromium's.

  Gate: `tests/pages/lb-cjk.html` (boxes 21 of 21, regions 21 of 21), `lb-latin.html` (20, 20), `lb-wordbreak.html`
  (25, 25), `lb-intrinsic.html` (floats, width: min-content, table cells, flex items and inline blocks: 35, 35),
  `lb-punct.html` (34, 34), `lb-vertical.html` (vertical CJK columns: 8, 8), `lb-emoji.html` (14 boxes) and
  `lb-hyphens.html` (26, 26), each held to Chromium; `linebreakvals.html`'s computed values (48 of 48); every
  earlier page's boxes, regions and values as they were (the wm-*.html pages' too), and its drawing byte for byte
  (214 of 216 renders) but two that now set Chromium's lines: `text.html` (its hyphenated paragraph's last word
  whole on the last line, not hyphenated) and `enc-shift_jis.html` (its Japanese broken between characters);
  `tests/exec/linebreak` (50 strings in ICU's five rule sets, ten configurations of Blink's iterator and grapheme
  clusters: 1,350 lines, the oracle's and ICU 78.3's; valgrind clean). Its cost (`docs/performance.md`): a page of
  ASCII text breaks as before, at its spaces (the large page's layout 494.1M instructions, then 496.3M, +0.45%);
  a page of Japanese and Chinese is broken between its characters (`tools/gen-cjk-page.py 100`, 41,500 code
  points: 352.3M, where main breaks none of its paragraphs, then 491.9M, of which line breaking 75.3M); the fast table's pairs past
  ASCII are asked of the rules as they are met (made whole at once, a page's first break cost 47M).
- **12al The CSS Object Model** (`src/css/cssom.c`, `src/css/cssom_decl.c`, `src/css/cssom.h` and
  `cssom_int.h`: the model, CSS Syntax 3's tokens, the rules', selectors', media queries' and
  declarations' parsers and Chromium's serializers; `src/css/cssom_props.h`, which
  `tools/gen-cssom.js` writes from Chromium's own property list; the bindings in `src/script/cssom.c`;
  the sheets a script changed and the trees' adopted sheets read by the cascade in `src/css/css.c`
  through the module's registry), each part measured in Chromium first:
  - `document.styleSheets` and a shadow root's: a live StyleSheetList of each connected style
    element's (HTML's or SVG's, of CSS's type as it is written) and stylesheet link's sheet, in tree
    order; each a CSSStyleSheet with ownerNode, href, title (its owner's attribute as it is now),
    media (a MediaList: mediaText, item, appendMedium, deleteMedium, its owner's media attribute
    until a script sets it, set from the attribute again when that changes), disabled (a disabled
    sheet stops applying), parentStyleSheet, ownerRule and type; `element.sheet`. A sheet is made
    when first asked for and kept while its owner's children and place hold (the DOM's mutation
    log read at the next ask): a text set anew, a text node added or changed, a move, a removal, a
    type or rel changed, each a new sheet, as Chromium makes one (the same text set again by
    textContent, a no-op now as in Chromium, keeps it). A file: page's linked and imported sheets
    are not readable (Chromium's SecurityError, each message its). On the way: a style element of
    another type than CSS's (`type="text/less"`, `" text/css "`) is no sheet to the cascade either,
    until its type is set to CSS's (Less's browser build relies on both); a style's, a link's and a
    source's `media` reflect their attribute, a style's set by script applying at once; a style
    element's `disabled` is its sheet's flag, a link's its attribute, under which it has no sheet
    and the cascade reads none;
  - `cssRules` (and `rules`), a live CSSRuleList, of Chromium's classes: CSSStyleRule (selectorText
    writable, style, its nested rules), CSSImportRule (href, media, layerName, supportsText,
    styleSheet), CSSMediaRule, CSSSupportsRule, CSSContainerRule (containerName, containerQuery),
    CSSLayerBlockRule, CSSLayerStatementRule (a frozen nameList), CSSFontFaceRule, CSSKeyframesRule
    and CSSKeyframeRule (appendRule, deleteRule, findRule, an index getter, keyText and name
    writable), CSSPageRule and CSSMarginRule, CSSNamespaceRule, CSSPropertyRule, CSSCounterStyleRule
    (its descriptors writable, a system only within its algorithm), CSSScopeRule,
    CSSStartingStyleRule, CSSFontFeatureValuesRule, CSSFontPaletteValuesRule, CSSViewTransitionRule,
    CSSPositionTryRule and CSSNestedDeclarations; their prototypes, constructors and constants as
    Chromium's; each rule's cssText, selectors, preludes and values as Chromium writes them
    (forgiving lists, `&` given where a nested selector has none, media queries' general enclosed
    text, colours, calc() folded, shorthands from their longhands by StylePropertySerializer's
    rules);
  - the changes: insertRule and deleteRule on a sheet, a grouping rule and a style rule (a text that
    is no rule read again as nested declarations there), addRule and removeRule, each refusal
    Chromium's exception and message (SyntaxError, IndexSizeError, HierarchyRequestError,
    InvalidStateError, NotFoundError, NotAllowedError, SecurityError, the bindings' TypeErrors); each
    change seen by the next rendering: the changed sheet's rules written back to the cascade's
    registry once a change, read in its owner's place (its own text otherwise, so a page touching no
    CSSOM is cascaded as before);
  - constructed sheets: `new CSSStyleSheet({ media, disabled, baseURL })`, `replace()` (a promise of
    the sheet) and `replaceSync()`, @import refused with Chromium's console warning;
    `document.adoptedStyleSheets` and a shadow root's: an observable array (a proxy whose set,
    deleteProperty and defineProperty traps keep WebIDL's rules: a value converted before it is
    checked, a sequence converted whole before any is checked, an index past the end and a longer
    length refused), each tree's sheets applied after its own (CSS Cascade 5), a sheet adopted by
    two trees, a frame's sheet refused as another document's. The engine's proxies now refuse a
    falsish set trap's assignment in strict code (V8's TypeError);
  - CSSStyleDeclaration, a rule's and an element's: getPropertyValue, getPropertyPriority,
    setProperty with a priority, removeProperty, cssText, length, item(), an index getter, named
    properties camel-cased and as CSS writes them, custom properties; an element's style the same
    object each read, its declarations kept in their order as Chromium's inline style keeps them
    (an important one where it was set) while its style attribute is the text they were written as;
    the attribute written at each change, left empty (`style=""`) when the last declaration goes, as
    Knockout's visible binding leaves it, where the earlier splice took it away.

  Gate: `tests/integ/script-cssom.sh`, seven pages' consoles against Chromium's line for line
  (`cssom-sheets.html` 57 lines, `cssom-rules.html` 89, `cssom-text.html` 330, `cssom-edit.html` 78,
  `cssom-adopt.html` 68, `cssom-decl.html` 343, `cssom-styletype.html` 8: 973 in all), again with a
  collection at every chance (`tests/integ/script-gc.sh`); `cssom-apply.html`'s boxes, a page whose script inserts, deletes and
  edits rules, disables a sheet, changes a sheet's media, sets a style element's text anew and adopts
  sheets in the document and in declarative shadow trees (18 of 18 within 1px of Chromium's,
  `tests/integ/boxes.sh`); `tests/exec/cssom_text`, 528 sheets, rules and declarations parsed and
  written back, its 688 lines Chromium's (`tests/exec/cssom/chromium.js`), valgrind clean. Measured
  and not followed: Chromium 153 does not restyle when a tree's adopted sheets are only reordered (the
  same sheets in another order), its styles the earlier order's until another change; here the new
  order applies (the gates read no such reorder's styles).

  Cost (`docs/performance.md`, `tools/gen-cssom-page.py`): a restyle after `insertRule` costs what
  any change's does here, the whole page cascaded and laid out at the next read (28.4 ms on 2,000
  items, a class's 27.0; Chromium's 0.80 and 0.13, incremental); a hundred inserts read once 33.7 ms
  against a hundred classes' 33.8; a page that touches no CSSOM as before (news.html's cascade 0.60
  ms, then 0.65; the scripted page's scripts 6.9 ms, then 7.1: the interfaces made, 0.58 million
  instructions); inline styles, now checked and written as Chromium writes them, 10,000 writes and
  5,000 reads in 24.6 ms, where the earlier splice took 15.5 (Chromium 8.7).
- **12be Sizing by ratio, and the floats' and tables' leftovers** (`src/layout/ratio.c` and `ratio.h`, new, the sizes'
  arithmetic; `src/layout/floats.c` and `floats.h`, new, where a float and a box beside floats go;
  `src/layout/tablerows.c` and `tablerows.h`, new, the heights of a table's rows; `src/css/tableattr.c` and
  `tableattr.h`, new, its attributes; `src/css/oldattr.c` and `oldattr.h`, new, the old attributes of the other
  elements; `src/layout/layout.c`; `src/script/view.c`; `aspect-ratio`, `text-align-last` and `tab-size`, and
  `text-indent`'s keywords, in `contracts/css.pl`, `src/css/css.c`, `src/css/cssom_decl.c` and
  `prolog/amb/rules/css.pl`), each rule measured in Chromium 159 first, by hand and on random pages (`4,000` to `8,000`
  boxes or trees of each kind, every box's place and size compared), Blink's LayoutUnits kept (a size taken through a
  ratio is a 64th of a px rounded down):
  - `aspect-ratio` (CSS Sizing 4, 4): read, computed and written as Chromium does (`auto || <ratio>`, `W / H`, a ratio
    of nothing as auto's, calc() held at 0); the `width` and `height` attributes of an img, a video, a canvas and an
    image input its presentational hint, `auto W / H`, so that a page keeps an image's room before its file is read;
  - a block, an inline-block and a float: the width of a definite height (at least the min-content width: the automatic
    minimum), else the height of the width (at least the content's: `min-height: auto`), neither held up where the box
    scrolls or has a minimum of its own; `min-` and `max-width` and `-height` each holding the other axis through the
    ratio; the border box's ratio under `box-sizing: border-box`, the content box's beside `auto`; the height it gives
    definite for percentages, and its last child's margin kept in; the box's own min- and max-content widths, which its
    container shrinks to, of its height through the ratio;
  - a positioned box: its offsets make its width definite, or its height where the width is not, and the ratio gives
    the other;
  - flex items: the base size of a definite cross size through the ratio, a single line's stretch definite before it;
    the automatic minimum (Flexbox 1, 4.5) the smaller of the content's and the ratio's; an item laid out again when
    its line's cross size gives its main one's content another, or a container is given a height after its items were
    laid out in none; a column's items likewise;
  - grid items: `normal` stretches an axis alone where the other is of the ratio, both where both are asked; each
    item's contributions to its tracks through it, the columns sized again from rows that a ratio's items made
    (Grid 1, 11.1's second pass); a grid container of a ratio measured as if it had none;
  - replaced elements: the ratio named over the natural one, or the natural one first beside `auto`; an image with no
    size of its own, an SVG of a viewBox alone, a video and a canvas; CSS 2.1's table (10.4) of limits met both ways;
  - what the pages measured for these also held: `safe` and `unsafe`, `left` and `right`, `self-start` and `self-end`
    in flex and grid containers and on positioned boxes (`align-self` and `justify-self` between their offsets), items
    and lines too large for their container, reversed lines, right to left; a positioned child's static position in a
    flex or grid container, in a line and in a block of either direction;
  - `text-align-last` (CSS Text 3, 7.2), under each `text-align` and direction; `text-indent`'s `hanging` and
    `each-line`, in min- and max-content widths too; `tab-size`, a number of the block's own spaces or a length, its
    stops from the content box's start, right to left too;
  - floats among margins that collapse, as LayoutNG places them: a block's place in its formatting context is known
    once a border, a padding, a line that shows, a child with a height or a clearance resolves it; a float met before
    that goes where the margins met so far would put the block, and the block is laid out again when more margins, its
    own or a child's, a child's child's, move it; so a float between two blocks goes after the first one's own margin,
    at a parent's start after the parent's and what collapses through it, below what its `clear` asks, in a block of
    its own formatting context after no margin of its container's; a block that makes its own formatting context goes
    beside the floats where it fits, its margins the floats' room, or below them, each line-high opportunity tried in
    turn, its margin above parted from its container's where it is pushed down; right to left too; a line breaks at
    the space before a float; `getComputedStyle`'s margins of a box beside floats, what is left there;
  - tables (`src/layout/tablerows.c` and `tablerows.h`, new, the heights of rows and row groups in LayoutUnits;
    `src/css/tableattr.c` and `tableattr.h`, new, what a table's attributes ask of it and of its parts), laid out from the
    flat tree with the anonymous objects CSS 2.1, 17.2.1 asks for, a generated box's too (the clearfix's, which had ended
    the engine with a segmentation fault): `inline-table` a table in its line, a replaced element or a form control of a
    table's or a part's `display` the block, inline block or cell Chromium makes of it;
  - `visibility: collapse` on rows, row groups, columns and column groups: everything measured as if they were there, then
    no room for them, nor a spacing before them; a cell spanning some of them keeps the others' room; nothing painted of a
    cell that begins in a row, or stands in columns, that are gone;
  - the heights: percentages of rows, row groups and cells of the table's height, what is left shared as Blink shares it
    (the bodies first, automatic heights before lengths before percentages, a rowspan's among its rows); the table's own
    `height`, `min-height`, `max-height` and `aspect-ratio`, a flex or grid container's or a stretch's (captions in these
    alone); percentages of a cell's height in what it holds, once its rows have theirs, and scrollers in it;
  - columns that run from the right in a right-to-left table, the first one's spacing at the right edge; captions with
    their margins outside the table's box; cells aligned on the baselines of what they hold;
  - the attributes `border`, `frame`, `rules`, `cellpadding`, `bordercolor`, `valign`, `height` and `align` (of the table, a
    float or in the middle; of a caption, its side), read from the table for its cells and groups as Blink reads them; the
    user agent's sheet of Chromium 159 (no gray: borders of the text's colour, bevelled from it);
  - what the pages measured for these also held: a `<br>` that ends an inline element makes no line after its own; the
    baselines of block-level form controls, of buttons by what they hold and of boxes that scroll (held to their border
    boxes; in an inline block a scroller's bottom margin edge); `display: -webkit-box` along a row; a fieldset of a height
    (the whole box's, its legend's room taken from the content), in an inline block and a grid too, where its legend had
    been left out, and the legend's place across (its `text-align`, center, left or right);
  - lines about what does not wrap: where a line may break beside an element of `white-space: nowrap` (or `pre`), an
    atomic box in one, a space before or after one, each place held to Chromium's (a space breaks by its own style; an
    edge between two pieces by the style of the box they part in; an atomic box by its parent's); a line that overflows
    ends at the last place it went past; the elements that end at a line's end, empty ones and the spaces before them
    counted, or not, as Blink counts them; the same places in the min- and max-content widths, and beside floats;
  - a line too wide that may break nowhere, under `overflow-wrap: break-word` or `anywhere` (or `word-break:
    break-word`), whatever does not wrap in it: broken after the most of it that fits, between two letters of what
    wraps, after an element that does not wrap (none where a space ends that), an atomic box or a float, the ends of
    elements counted with what they end; no break before an atomic box after a no-break space, an opening bracket or a
    quote in the min-content width, though the line itself may break there;
  - the spaces `white-space: pre-wrap` keeps: they hang at a line's end, on past the edges of elements, are left out
    where a line is aligned, and count in the max-content width; those `pre` keeps take their room there; `white-space:
    break-spaces`, a line breaking after each space and tab, none of them hanging;
  - what stands where a line breaks, as Blink's LineBreaker leaves it: a positioned box with no offsets right after the
    space stays on the line before where the space fits; else it goes to the next line, as it does after an empty
    element or a float; a float met there stays, but goes on with an element still open whose text follows; a line that
    goes back to an earlier place has the floats' band it had there; in bidirectional lines such a box is at the level
    of the line's end;
  - past a styled `::first-line`: a long word broken in it under `overflow-wrap`, which had ended the program where the
    line's letters are not as wide as their own, and the elements that go on after it, each in its own strut again;
  - the strut of every inline element on a line (no-quirks mode): an empty one, or one of an image alone, brings its
    line height, its font and its `vertical-align` to the line, as CSS 2.1, 10.8.1 has it; in quirks mode a line of a
    `<br>` alone the `<br>`'s own;
  - the floats met in a line: those before its first word placed with it and kept, a later one beside it where it fits,
    else below; taken back and placed again with the line where the line breaks before it, or goes down for want of
    room for its first word;
  - `text-align: -webkit-left`, `-webkit-center` and `-webkit-right`, which move the blocks in a box too, and what asks
    for them: `center`, the `align` attribute of a `div`, a `p` and a table's parts, a `caption`; `justify-self` and
    `justify-items` on block-level boxes (CSS Align 3, 6.1: any value but `normal`, `auto` and `stretch` shrinks the
    box to its content and places it), `anchor-center` as `center`;
  - the old attributes (`src/css/oldattr.c` and `oldattr.h`, new): an `hr`'s `size`, `width`, `color`, `noshade` and
    `align`; an image's, an `iframe`'s, an `object`'s and an `embed`'s `align` (a float, or its place on the line),
    `hspace`, `vspace` and `border`; a `br`'s `clear`; a list's `type`; a `font`'s `size` and `face`; `background` on
    the body and on a table's parts; the body's margins; no `width` of zero on a table, nor a `width` or `height` of
    zero on a cell;
  - an image that could not be loaded, laid out as what Chromium makes of it, a block container of a broken image's
    icon (16px square, floated to its start) and its alt text, which wraps: in a line an inline-block that takes
    neither width nor height; with no alt text and a width and a height, or one of them and a ratio, a box of that size
    edged in silver; in quirks mode such a box where it has either, whatever its text; as an item of a flex or grid
    container, positioned, floated, in what shrinks to it (its alt text had been one line in a replaced element's box);
  - `align-content` on block containers (CSS Align 3, 5.1): their lines, blocks, floats and the places of what is
    positioned in them set in the middle or at the end of what a height, a minimum, or a flex or grid container leaves
    them; the formatting context it makes, and an `output` element's;
  - where a positioned box with no offsets stands (CSS Position 3, 4.1): met in a box of another writing mode than its
    containing block's, at the corner that mode has there; its `align-self` in the height of the line it is met in, its
    `justify-self` about the point the line comes to; among blocks, by both where it was block-level, by neither where
    it was not; and a baseline that `position: relative` does not move, a box whose offsets leave it less than nothing.

  Gate: `tests/pages/ratio-block.html` (86 boxes of 86), `ratio-abs.html` (49 of 49), `ratio-replaced.html` (89 of 89),
  `ratio-flex.html` (165 of 165), `ratio-grid.html` (152 of 152), `flexalign.html` (397 of 397), `gridalign.html` (410
  of 410), `absalign.html` (484 of 484), `textlast.html` (364 of 364) and `tabindent.html` (463 of 463), each box
  within 1px of Chromium's (`tests/integ/boxes.sh`), with `floatmargins.html` (890 of 890: 189 cases and 60 random
  trees), `floatbeside.html` (691 of 691) and `gentables.html` (52 of 52); `usedmargins.html`'s console (168 lines,
  `tests/integ/script-view.sh`); `ratio-cards.html` drawn as Chromium draws it (27 regions of 27,
  `tests/integ/paintref.sh`: a page of cards, thumbnails, a grid gallery, a hero and avatars, each by ratio);
  `aspectvals.html`'s computed values (179 of 179, `tests/integ/cssref.sh`); every other page's boxes, regions and
  values as they were. Of the tables: `tablerows.html` (1,152), `tableshares.html` (588), `tablegone.html` (771),
  `tablecells.html` (812), `tablesize.html` (1,200), `tablebase.html` (1,433), `tablertl.html` (425), `tablecaps.html`
  (1,598), `tableanon.html` (549), `tablekinds.html` (1,302), `ctlbase.html` (1,110), `scrollbase.html` (216),
  `brends.html` (162), `fieldsets.html` (1,128), each box of theirs, 12,446 in all, within 1px of Chromium's (within
  0.02px as measured); `tableattrs.html` (2,660 of 2,660 computed values) and `bevels.html` (32 of 32 regions drawn).
  Of the lines and what stands in them, of blocks and old pages: `nowrap.html` (1,272), `struts.html` (66),
  `struts-quirks.html` (66), `floatlines.html` (1,272), `blockalign.html` (1,823), `blockcontent.html` (622),
  `altimg.html` (1,510), `quirks-altimg.html` (1,510), `absframes.html` (1,620), `absself.html` (1,596),
  `absbreak.html` (1,474), `floatbreak.html` (1,060), `emergbreak.html` (1,677), `keptspaces.html` (1,645),
  `firstlines.html` (491), `olddims.html` (874), `oldpage.html` (42), every box (`oldpage.html`, a page of the web's
  first years); `alignvals.html` (271) and `oldattrs.html` (2,340 computed values). Of the random pages, blocks 3,996
  of 4,000, replaced boxes 4,000 of 4,000, positioned boxes 2,995 of 3,000, flex trees 1,480 of 1,500, grid trees 1,493
  of 1,500; of 9,000 trees of blocks, floats, clears and lines 8,994, where the float layout before had 5,926 (in the
  six left Chromium keeps the place it found for a float before a margin above it was known); of 10,000 tables every
  box; of 2,500 lines of inline elements and forced breaks all (2,256 before), of 3,000 of nowrap elements, atomic
  boxes and floats 2,990 (2,644 before), of 2,500 of the same under `overflow-wrap` 2,486 (2,122 with those rules
  alone), of 2,000 of kept spaces 1,995 (1,867), of 2,500 with a styled `::first-line` 2,130 (many had ended the
  program).

  Cost (`docs/performance.md`; callgrind's instructions, `ambitious render`, against the build before this package): the
  large page's layout 533.4M, then 535.8M (+0.4%), its cascade 59.4M, then 59.8M (+0.7%: three values more a style); the
  layout of news.html, layout.html and text.html 0.1 to 0.2% less, of flex.html the same (11.3M); of a page of nested
  flex and grid containers (60 cards, 1,900 elements, five deep) 68.1M, then 72.9M (+7.0%: each item's limits resolved
  for its base size, its automatic minimum and its stretch). The tables, against the build before them: the large page
  (200 tables, 2,400 cells), layout 536.0M, then 538.9M (+0.5%), cascade 55.2M, then 56.3M (+1.9%: what a cell asks of
  its table's attributes); news.html, layout.html, text.html and flex.html within 0.2%; the nested containers +0.8%.
- **12bd Nested rules, and the scoped trees' leftovers** (`src/css/nesting.c` and `src/css/nesting.h`,
  new: a block read as declarations and rules in their order, a nested rule's selectors made ones that
  stand alone; `src/css/css.c`'s reader of rules written again about them, its matcher's featureless
  host, its scopes, its names by tree; `src/css/cssom.c`, whose reading of nested selectors is the
  cascade's too now; the records `cnest` and `cscope` in `contracts/css.pl`; the rules' names in
  `prolog/amb/rules/css.pl`), each part measured in Chromium 159 first:
  - nested style rules (CSS Nesting 1), wherever a sheet comes from: a page's, a link's, an @import's,
    an adopted one, a shadow tree's, one a script changed. The selector list is read by the CSSOM's
    parser (Chromium's canonical text of it: `&` given where a selector names none, a combinator that
    leads it, `&` in functions, twice, after a type), and one that is none drops its rule alone, what
    follows read on. Each complex selector then stands alone: what its parent matches is written for
    its `&` (`.a { .b & { } }` is `.b .a`, `.a { &:hover { } }` `.a:hover`, a list's or a descendant's
    parent `:is()`), so the rule buckets, the ancestor filter, the matcher and the facts take it as
    any rule's, the specificity `:is()`'s. An `&` in no style rule is `:where(:scope)`; a parent whose
    subject is a pseudo-element is matched by no `&`;
  - declarations after a nested rule, and those of `@media`, `@supports`, `@container`, `@layer`,
    `@scope` and `@starting-style` in a style rule, in their place in the order of appearance, each of
    the rule's selectors with its own specificity; `@scope` in style rules and in one another, a
    nested scope's root below its outer's, `:where(:scope)` declarations of its own; blocks read on
    past what is none, a thousand deep (a sheet of 100,000 nested `@media` stopped the browser);
  - the reasoner: a nested rule's selector is the one that stands alone, and `css_rule_path/2` how it
    is written, the selector lists of the rules about it first (`['.card', '& .title']`):
    `css_explain/3` names a nested rule `nested('.card .title', ['.card', '& .title'])`, a rule
    that is not one by its selector as before, the diagnostics say both; `css_scope/5` and
    `css_rule_scope/2` give a rule's scope, the scope that one is in and its root's element;
  - the scoped trees' leftovers: `:host` in `:is()`, `:where()` and `:not()`, `:has()` beside it, the
    host featureless to all else (each simple selector true, false or not askable of it, and which
    rules it is asked at all, as Chromium files them); an `@scope` without roots in a shadow tree
    rooted at its host, a link's or an adopted sheet's too, `::part()` and `::slotted()` in a scope, a
    pseudo-element's rules ranked by their scope's distance; cascade layers each tree's own;
    `@keyframes` found in the tree that declared the animation's name, `@counter-style` there and in
    the trees about it, `@font-face` and `@property` the document's alone;
  - on the way: escapes in selectors' names and strings (`.a\:b`), a comment within a compound
    (`.a/**/.b`), `:nth-child(An+B of S)`, a list with one selector that is none, or a `:not()` or a
    `:has()` with one, dropping its rule, what a forgiving list leaves out counting nothing in its
    specificity, a bracket left open holding all that follows it, a declaration whose value has a
    broken string or a bracket none opened passed over, an at-rule in a style attribute passed over to
    its block's end, `&` and `:scope` in a script's selectors the element it asks from, insertRule's
    refusals of what may not be nested; the order of a sheet's rules (what may stand before an `@import`
    and an `@namespace`, where what is no rule changes nothing), an `@import`'s `layer()` and
    `supports()`, layers' names held to their grammar; the at-rules in an `@starting-style` read, as a
    layer first named there has its place, though its style rules hold at no time a page is at rest;
    `:scope` in the argument of `:host()`, which is no element, and an `@scope`'s root above the host of
    its tree, as Chromium looks for one.

  Gate: computed values (`tests/integ/cssref.sh`): `nesting.html` 88 of 88, `nesting-decls.html` 163 of
  163, `nesting-linked.html` 27 of 27, `nesting-lists.html` 78 of 78, `nesting-shadow.html` 146 of 146,
  `sheet-order.html` 76 of 76;
  boxes (`boxes.sh`): `nesting-names.html` 19 of 19 (counters, markers), `nesting-page.html` 29 of 29,
  `nesting-pseudo.html` 26 of 26; `nesting-page.html`'s 29 regions (`paintref.sh`); `cssom-nesting.html`'s
  365 console lines (`script-cssom.sh`); `tests/integ/nesting.sh`, the reasoner's explanations, losses,
  paths and scopes over a page; `tests/exec/css_nesting`, 160 made sheets of 4,329 rules, nested and
  not, each rule read the same by the cascade and by the CSSOM, 80 of the sheets written out flat too
  and every element's style the same, valgrind clean. Beside the gate, 1,950 made pages of such sheets
  (1,250 with scopes, 900 in shadow trees) against Chromium's answers: 1,946 the same. Measured and not
  followed: Chromium answers a `:has()` that names `&` or `:scope` once for all scoping roots; the four
  other pages differ by a scope's roots, which it keeps as one rule had them for the scope's others (a
  `:host()` with an argument asks them of the host as of any element); an argument a forgiving list
  drops counts as a class there when it names `&` or `:scope`.

  Cost (`docs/performance.md`; callgrind's instructions against main's build): a page without nested
  rules costs less than it did, the cascade of news.html 4.18 million (4.66 before), of layout.html
  5.39 (5.88), of the large page 55.1 (59.4), of a sheet of 4,000 rules 202.1 (229.5): a sheet's scans
  stop by a table of what each byte is, a selector of types, classes, ids and combinators is told
  sound at one pass, a sheet with no comment is read where it lies. The large page with its rules
  written nested, 56.4.
- **12at The core platform, item 1: the interfaces** (`src/script/idl.c` and `src/script/idl.h`, the runtime and,
  at its head, how a member, an interface, an event or a native is added; `src/script/idl/*.pl`, the facts, an area
  a file, names alone; `tools/gen-idl.pl`, which writes from them and `tests/chromium.idl` the table
  `src/script/idl_table.c` and each unit's cases; `src/script/reflect.c`, the content attributes reflected by table;
  `src/script/elements.c`, the elements' members; the engine's part in `src/js/vm.c`, `proxy.c` and `js.h`). What
  each unit found by comparing names, on every object anew, is one table (with item 2's members 2,062 rows over 242
  interfaces), and a page sees the interfaces as Chromium's bindings make them. No feature was added:
  - each interface an object with its parent, name, length, statics and constants; its prototype's attributes real
    accessors (the same function each read, its name, length and source text V8's), its methods, constants,
    `Symbol.toStringTag` and `Symbol.unscopables`, in Chromium's order and with its flags; the window's own members
    with theirs, among them the interfaces' names, `Window.prototype` over the named properties' object,
    `EventTarget` above all of it; an attribute Chromium lets a script replace replaced by an assignment, a script's
    `var`, `let` and `function` of the window's names as V8 has them;
  - Web IDL's order of lookup: a list's items and a form's controls where the interface has them, then the object's
    own properties, a class's members, the interfaces', whatever a script patches, deletes, defines, puts between or
    asks through a proxy, `Object.create(element)` or `Reflect.get` with a receiver; `in`, `for...in`,
    `Object.prototype.toString`, the refusals of freezing and of an index or a name written or deleted;
  - the checks in one place, in Chromium's words: the receiver, the arguments' number, a constructor called without
    `new`, an interface that has none, an attribute with no setter in strict code, a promise rejected in place of a
    throw; an event's dictionary read in Web IDL's order and converted to its members' types, so that an event
    interface that is only its fields needs no C;
  - `HTMLInputElement`'s, `HTMLAnchorElement`'s and the other elements' members on their own prototypes, a class of a
    custom element or a customised built-in found before them; `XMLHttpRequest`, its upload and the target they share,
    `Request`, `Response`, `Headers` and `ProgressEvent` the same, so that a script's patch of `XMLHttpRequest.prototype`
    or of `fetch` reaches every request;
  - what an iterable gives (`entries`, `keys`, `values`, `forEach`, `Symbol.iterator`): a word in the facts, and one
    function in C that answers an object's i-th pair as it is now. An iterator is Chromium's, live, with its own
    prototype and tag: before, a `FormData` and a `Headers` gave an array's over a copy;
  - a value no conversion takes (a symbol, a BigInt, an object that gives no primitive) refused in the member's words,
    a dictionary's member named after it, V8's own words last; an error the page's code throws meanwhile left as it is;
    an enumeration's unknown word passed over with Chromium's warning;
  - an attribute that writes to one of its object's own (`el.style = 'color: red'`, `classList`, `media`, `location`):
    a word in the facts as well.

  How it works: an interface's prototype is an ordinary object of the engine, made when its first instance or its
  interface object is asked for, with all its keys in its shape from the start; what is not made is the functions. A
  member's slot holds its row's number: the engine reads and writes the attribute through the row, its caches keep
  the row, and a function is made, once, when a descriptor or a method's value is asked for. So nothing of the lookup
  is the host's own: the order of keys, deletion, definition, descriptors, patches are the engine's ordinary rules. The
  package was planned with prototypes empty until looked at whole; each of those operations would have needed a
  second way for a member not there yet, where a key costs some 250 instructions. A cache that looks past prototypes
  is kept as long as none of them changes: each is marked watched, and a change to a marked one clears the caches of
  host objects. The interfaces are numbered in the order of their tree, so that "is it a Node" is one comparison of
  two numbers, whatever its depth.

  Found on the way, in the engine: a key deleted and still in an object's shape hid its prototype's from a cache; in
  a `with` statement, or beside a sloppy eval's names, a comparison, a sum, a return and `i++` read the function's own
  variable whatever the object held; `Object.create`'s second argument took values alone (no getter, no flag, no
  symbol); the lengths of `Array.prototype`'s functions, the flags of `undefined`, `NaN`, `Infinity` and of the text
  coders' members; a computed style listed names as the cascade writes them (`background_color`).

  Then every member was asked in both browsers what it answers to another object, to null, to `new`, to too few
  arguments, to symbols and to plain objects, and every attribute that can be set was given 17 values and read back
  (`node tools/bench/ask.js [INTERFACE...]`; for a package, of its own interfaces before it is done): of 12,895
  answers 64 differ still, each a member's own work to come. Set right by it: `document.body` given an element; a
  title made when there is none, and read without its white space; a timer given text, run as a script whose `let` a
  later one sees; `hidden` given any value; the numbers of a `DOMRect`; `onmouseenter`, `onmouseleave` and a document's
  `onreadystatechange`, which ask nothing of their receiver; the order and the words of some twenty refusals.

  Gates: `tests/integ/idl.sh`, what a page sees of every interface against what was stored (`tests/ambitious.idl`)
  and against Chromium's: nothing beyond, of another kind, length, value, flag or order, but for one line with its
  reason; the counts; the generated tables current. `tests/integ/script-idl.sh`, twelve pages' consoles against
  Chromium's line for line (486 lines: `idl-shadow`, `idl-lookup`, `idl-kinds`, `idl-names`, `idl-window`,
  `idl-events`, `idl-custom`, `idl-pairs`, `idl-net`, `idl-fetch`, `idl-conversions`, `idl-setters`), again with a
  collection at every chance (`tests/integ/script-gc.sh`); `tests/js/lookup.js` against V8. Counted by
  `tools/bench/idl.js -d`: of 939 interfaces and aliases 789 were not there, now 696, item 2's six among them; of the
  others' members 1,860 lacked, now 1,291; 157 were beyond Chromium's, now none, and 99 of another kind, now 8, seven
  of them constructors still to come (`Text`, `Comment`, `Document`, `DocumentFragment`, `DOMRect`,
  `DOMRectReadOnly`, `CustomElementRegistry`).

  Cost (callgrind's instructions, the empty loop's subtracted, main's build before; `docs/performance.md` has the
  times): none of the operations a page makes most is slower. `firstChild` 419, now 373; `nextSibling` 422, 376;
  `id` 713, 637; `className =` 1,129, 1,130; `textContent =` 1,689, 1,701; `getElementById` among 1,000 elements
  147,655, 136,228; `appendChild` 1,713, 1,304; `classList.add` 3,778, 3,042; an event's `type` 492, 127;
  `window.innerWidth` 144, 144; a script's own property read 519, 128, and written 732, 105; `getAttribute` 1,904,
  1,546; `createElement` 1,732, 1,497; `addEventListener` 1,207, 671; `dispatchEvent` 5,660, 4,832. A page of one
  line of script 12.73 million, 12.56; the benchmark's scripted page 259.9 million, 254.4, its peak memory the same.
  The network's interfaces and the conversions, added after, left each within 16 instructions or 2% of what main's build
  of their day took, and brought the page of one line from 12.11 million to 11.94.

  Eleven libraries from npm, a page each that uses them as an application does, run to their end in Chromium; what
  each reads or calls there (every member of every interface recorded) that is not here yet:
  - React 19: `createElementNS`, where it stops; `getRootNode`, `reportError`, `MessageChannel`, `contentEditable`,
    `defaultValue`. With these written in by a script the page runs as in Chromium, but for the case of SVG's names
    (`viewBox`), which `createElementNS` keeps;
  - Vue 3: `createElementNS`, where it stops; `attributes`, `requestIdleCallback`, `trustedTypes`. So too as in
    Chromium with the first two written in;
  - Preact 11: `createElementNS`; as in Chromium with it;
  - Stimulus 3: `attributes` (`Attr`'s `name` and `value`), where it stops; as in Chromium with it;
  - Alpine 3: `attributes`, where it stops; a template's `content`, `importNode`, `visibilityState`, a control's `form`;
  - Svelte 5: `importNode`, where it stops; a template's `content`, `getRootNode`, `document.contentType`,
    `trustedTypes`;
  - lit 3: `createTreeWalker`, where it stops; `importNode`, a template's `content`, `hasAttributes`, `trustedTypes`;
  - jQuery 4: `createElementNS`, where it stops; `createDocumentFragment`, `attributes`, `document.hidden`,
    `selectedIndex`, a column's `span`, `getRootNode`;
  - DOMPurify 3: says it is not supported, for want of `document.implementation`, `createNodeIterator`, `NodeFilter`,
    `DOMParser`, a template's `content`, `createDocumentFragment`, `removeAttributeNode`, `attributes`, `trustedTypes`;
  - htmx 2: `XPathEvaluator`, where it stops; `attributes`, a template's `content`, `getRootNode`, a button's `form`,
    `URL`;
  - zone.js: runs, its page as in Chromium; it patches what it finds, and finds no `FileReader`,
    `IntersectionObserver`, `indexedDB`'s, `WebSocket`, `Worker`, `PromiseRejectionEvent`, `geolocation`,
    `performance.mark`, `webkitRequestAnimationFrame`.

  Two of Chromium's ways seen on those pages are still to come with the DOM's tree (12au): `<` and `>` in an
  attribute's value are written `&lt;` and `&gt;` by `innerHTML`, and a `style` attribute made by `el.style` takes its
  place among the attributes when they are next read, not when the style was set.
- **12at The core platform, item 2: event targets, exceptions and aborting** (`src/script/events.c`,
  `src/script/exception.c`, `src/script/abort.c`, the requests they end in `src/script/fetch.c`; the first three of the
  item's seven parts, the others under "Packages to come"), each case measured in Chromium 159 first:
  - `EventTarget` as a constructor and a base class (`class Store extends EventTarget`), any such object's listeners as
    a node's: `addEventListener`'s options (`capture`, `once`, `passive` with its default for touches and wheels at the
    window, the document, its element and its body, `signal`) read in Web IDL's order and refused in Chromium's words;
    `handleEvent` looked up at each call; at the target the capturing listeners first; one added meanwhile not called
    before the next dispatch, one removed no more; what a listener throws reported, the rest called;
  - an event's path made before its first listener runs, through the shadow trees, with the target and the related target
    as each step sees them; `composedPath()`, `eventPhase`, `srcElement`, `returnValue`, `cancelBubble`,
    `window.event`, `initEvent()`, `initCustomEvent()`; `dispatchEvent()` of an event under way refused;
  - `DOMException`, its codes and constants, and `QuotaExceededError`, an interface of its own as in Chromium: errors
    of the engine's, under `Error`. Every refusal of the DOM and the bindings is one (`e instanceof DOMException`,
    `e.code`), the member's name before its words. `localStorage` and `sessionStorage` hold 5 Mi code units an origin;
  - `AbortController` and `AbortSignal` (`abort()`, `timeout()`, `any()`, `reason`, `throwIfAborted()`, `onabort`) in
    `addEventListener`, in `fetch`, `Request` and a body's read, before, while and after the answer comes;
    `XMLHttpRequest` and `ProgressEvent` members of the interfaces' table, with `timeout`, `abort()`, an upload's
    events and the order of them all when a listener opens or sends the request again.

  How it works: the listeners of one target and type are a group, found through a hash, so that a dispatch asks once a
  node of its path and pays nothing for what listens to something else; a listener is found through a second hash, of
  its target, type, callback and capture, so that adding and removing one asks no other. What an event says of its
  target, its phase and its path is read from the dispatch under way, not written into it at each step. The loader
  answers a request at once, in real time; the time it took is kept, and an answer that took 20 ms or more waits in the
  page's time behind a timer or a timeout due before it, which may end the request.

  Gates: `tests/integ/script-events.sh`, five pages' consoles against Chromium's line for line (156 lines:
  `events-target`, `events-path`, `events-exception`, `events-abort`, and `events-net`, served), again with a
  collection at every chance and under valgrind (`tests/integ/script-gc.sh`). Counted by `tools/bench/idl.js -d`: 702
  interfaces were not there, now 696; 1,339 members of the others lacked, now 1,318; 3 were beyond Chromium's, now none;
  56 of another kind, now 34, all of `Headers`, `Request` and `Response`, which joined the table after (item 1).

  Cost (user time, the least of three runs; callgrind's instructions, a loop's own subtracted), main's build before:
  100,000 elements given a listener each 9.09 s, now 0.09 s; 100,000 listeners on one element 11.2 s, now 0.05 s, of a
  thousand types 12.1 s, now 0.07 s; one added and removed 100,000 times 16.9 s, now 0.03 s; 10,000 dispatches 30 deep
  past a thousand listeners of other types 0.98 s, now 0.013 s, with ten listeners on the path 0.042 s, now 0.012 s,
  with none 0.027 s, now 0.016 s. A dispatch to one listener 5,270 instructions, now 2,422; to none 4,494, now 1,647;
  `click()` 12,791, now 7,088; `new Event()` 1,605, now 1,393; the same listener added again 773, now 807; an event's
  `type`, read from the event and no longer from a slot of its own, 127, now 255. A page of one line of script 12.17
  million, now 12.03 million.
- **12bo Apps drawn in the browser** (what a page of the network, a React app among them, needs before it
  draws), each part measured in Chromium first; what is still to come of it is under "Packages to come":
  - what another origin's server permits, as Fetch has it (`src/net/cors.c`, `src/net/cors.h`: the CORS
    check, the preflight and its cache, the safelisted and the forbidden headers, Chromium's words;
    `src/net/ask.h`: a request's mode, credentials, redirect and cache modes, its header lines and
    body; `src/net/net.c`: the loader's hops held to them; `src/script/cors.c`: Chromium's console
    lines and a header list's guards; `src/script/fetch.c`): the `Origin` header (null for a file: page and after a
    redirect across origins), `cors`, `no-cors` and `same-origin`, the credentials modes with the profile's
    cookies, `Access-Control-Expose-Headers` and the seven names anyone may see, a response's own headers and
    status text; preflights by method, header name and value, their answers kept for their `Max-Age`; the
    redirect modes, a redirect across origins and what goes past one; the cache modes over a profile's cache;
    in `no-cors` mode the safelisted headers alone. The same for `XMLHttpRequest` (`withCredentials`,
    `upload`), module scripts and import maps, `<script crossorigin>`, `<link crossorigin>`, sheets,
    `@import` and `@font-face`. A page that is no file of this machine shows none in a frame either.
    `Headers`, `Request` and `Response` checked and worded as Chromium's. A URL of any length: a `data:` one
    whole, one past 8,191 bytes refused, never cut;
  - two faults of the collector found on the way, both in every page before: a suspended generator's or async
    function's frame held its environment by number, unmarked (`src/js/vm.c`; `tests/js/gcframes.js`, 24 lines
    as node's, which the engine before got wrong), and an event could be collected by a microtask between two of its
    listeners (`src/script/script.c`; `tests/pages/gc-host.html`).

  Gate: `tests/integ/script-cors.sh`, two servers of two origins (`tests/net/cors.js`), over HTTP/1.1 and
  HTTP/2, each page's console and each request the servers had, header for header, against Chromium's
  (`tools/bench/cors-references.sh`): `cors.html` 90 lines and 58 requests, `cors-credentials.html` 65 and 59,
  `cors-preflight.html` 231 and 153, `cors-xhr.html` 109 and 44, `cors-redirects.html` 78 and 61,
  `cors-elements.html` 74 and 34, `fetch-objects.html` 115 and 13, `fetch-cache.html` 47 and 24,
  `cors-file.html` 51 and 10; `cors-hostile.html` (heads of a megabyte, a thousand redirects) 24 lines under
  `ulimit -v`; `cors-local.html` (an http: page naming local files every way it can: none opened); again with a
  collection at every chance (`tests/integ/script-gc.sh`). A page of the disk costs what it did (`docs/performance.md`):
  callgrind's instructions of `ambitious render` 0.3% more on news.html, 0.1% on the large page.
- **12bt What a style sheet may say** (being built item by item; each part measured in Chromium 159 first; what is
  still to come of it is under "Packages to come"):
  - one evaluator of media queries (Media Queries 4 and 5; `src/css/media.c` and `media.h`, `src/css/cssmath.c` and
    `cssmath.h`, new), asked by the cascade's `@media` and `@import`, by `media` attributes, `<picture>` and `sizes`
    (`src/net/net.c`), by `matchMedia` (`src/script/window.c`) and by the CSSOM's media lists. Before it a query with a
    unit but px and em, a range, an `or`, or one of most features held of nothing: a page made with Tailwind or
    Bootstrap had its telephone layout. The whole grammar: ranges from either side (`40rem <= width < 64rem`), `and`,
    `or` and `not` nested in parentheses, `only`, what is unknown neither true nor false (Kleene's logic), `not all`
    for a query that is none; every feature Chromium 159 has, with its answer when it runs without a screen
    (`hover: hover`, `pointer: fine`, `scripting: enabled`, ...), the reader's preferences and the scale of `--scale`
    deciding theirs; lengths in every unit (`rem` and `em` of the initial font, never the root's), ratios as numbers,
    resolutions, `calc()`, `min()`, `round()`, `sin()` and the rest of CSS Values 4's math, read and simplified as
    Blink does it, for the text of a query is what Chromium writes of it;
  - the units of a font, of a line and of the page's box (CSS Values 4, 6): `ch`, `ex`, `cap` and `ic` as the element's
    own face measures them, a web font's too (`amb_face_measures` in `src/paint/font.c`; `src/layout/measure.c`, new, finds
    the face, and the cascade asks it through `src/css/measure.h` only where such a unit stands); `lh`, and the root's
    `rlh`, `rex`, `rch`, `rcap`, `ric`; `vi`, `vb`, `cqi` and `cqb` by the element's writing mode; `sv*`, `lv*` and `dv*`
    in all six directions; in vertical text set upright, `ch` down the line. They hold wherever a length is read: in
    declarations and `calc()`, in `font-size` (of the parent's font, as `line-height`'s `lh` is of its lines), in shapes,
    gradients, transforms, tracks, registered properties and container queries, in SVG's geometry and its attributes.
    Before it `ch` and `ex` were half an em, and a declaration with one of the others was dropped: a text with
    `max-width: 65ch` in a sans font of 16 px was 520 px wide, and is 578, as in Chromium. Found beside them: a `flex` or
    a `font` with a length the cascade reads later (`flex: 0 0 12ch`, `font: calc(1em + 1vw) serif`) lost it, a `font`
    with white space about its `/` was dropped, and an inner `<svg>` took its size from rules, where Chromium asks its
    attributes alone;
  - on the way: a frame's `<picture>` and `sizes` chosen in the frame's own viewport, a sandboxed frame without
    scripts shows its `<noscript>`.

    Gate: `media-query.html`, 907 queries through `matchMedia`, media lists and sheets, line for line Chromium's
    (`tests/integ/script-cssom.sh`); `sizes.html`, 283 of 283 images as wide as Chromium's (`boxes.sh`);
    `media-frames.html`, the queries of five frames, of their own size, drawn as Chromium draws them (`paintref.sh`).
    A query a million parentheses deep, one of a million `and`s and a list of a million queries end in 2.8 s of CPU.
    `units-font.html`, 134 of 134 boxes sized in every unit in eight fonts, horizontal and vertical, and `units-web.html`,
    42 of 42 in web fonts, within a pixel of Chromium's (`boxes.sh`); `units-svg.html`, 14 of 14 regions of an SVG's
    attributes (`paintref.sh`). valgrind finds nothing in any of the pages.

    Cost (callgrind's instructions of `ambitious render` against main's build): none a page without media queries pays;
    the cascade of news.html 4.217M and 4.229M, of layout.html 5.425M and 5.418M, of the large page 55.28M and 55.22M,
    the pages in all within 0.01%, their pixels the same. The units add 80,000 instructions to a page (0.04% of news.html:
    its cascade 4.229M and 4.308M), and a font's measures are asked only where a unit needs them.
- **12bf Errors' stacks and deep recursion, as V8 has them** (`src/js/stack.c`, new: what an error keeps of the
  calls it was made in, their text, the call sites, what a console says of a value nothing caught; `src/js/json.c`,
  `src/js/fromasync.c` and `src/html/place.c`, new; the places in `src/js/compile.c`, the calls in `src/js/vm.c`),
  measured in node 22 (V8 12.4) and Chromium 159 first: `ambitious js` answers as node, a page as Chromium where
  the two differ:
  - an error's `stack`: the header as V8 builds it, then a line a call with V8's names (`Object.m`, `Class.m`,
    `Function.from`, `new C`, `get x [as y]`, `async f`, `Promise.all (index 1)`, `Array.map (<anonymous>)`, an
    eval's origin) at V8's line and column: a call's, an operator's, a property's, a pattern's, a `throw`'s place. It
    is the accessor V8 has; `Error.stackTraceLimit`, `Error.captureStackTrace`, `Error.prepareStackTrace` with a call
    site's 23 methods, `//# sourceURL=`. In a page the places are the document's, an `on*` attribute's counted from
    its element's start tag's end. The places are kept beside the code, one for each third instruction, some two bytes
    each, and read only when a stack is;
  - V8's words for what cannot be called, constructed, iterated or taken apart, the expression named as V8 prints it;
    an error's own message and name as the console has them, whatever was thrown;
  - recursion through the engine's own functions as deep as V8's or deeper (a `map` callback to 12,000 levels, node's
    3,394; a getter, `sort`, `toJSON`, `valueOf`, a proxy's traps likewise): what bounds it is the machine's stack, of
    which the process asks for 64 MB, and past it stands V8's RangeError. The parser, JSON, regular expressions,
    proxies over proxies and arrays in arrays are bounded by the same measure: no page ends the process by nesting;
  - `Array.fromAsync`; the parser's early errors as V8 has them, its words with them; sloppy code's functions in blocks
    and as an `if`'s branch (Annex B.3.3 and B.3.4), `super()`, `this` and `new.target` in arrow functions and evals,
    the scope of parameters with defaults, the generators' and async functions' own constructors, the names functions
    are given, `JSON.stringify`'s replacers and `toJSON`, typed arrays' `from` and `of` by subclasses,
    `Function.prototype[Symbol.hasInstance]`.

  Gate: 51 scripts of `tests/js`, 9,793 lines, each as node's; four pages, 507 lines, as Chromium's console has them
  (`tests/integ/script-stack.sh`; `tools/bench/console.js --stacks`); of test262-parser-tests' 1,399 programs that must
  not parse the 1,384 node refuses, and its 3,962 that must all parse; every kind of recursion to its RangeError and
  chains of 200,000 proxies, prototypes, bound functions and nested arrays, under stack limits from 1 MB up, with no
  crash. The cost: `docs/performance.md`.
- **Where unfinished work is.** A finished item goes to `main` at once. What is still being built is copied to
  the branch `claude/lucid-keller-u34ns3` every ten minutes while work goes on, each package's commits and what
  is not committed yet, with the packages' briefs: its `README.md` lists them and says how to take one up again.
  Nothing is developed on that branch; once its packages are on `main` it can be deleted.
- **Packages to come.** What a page's scripts find missing was measured on 2026-12-23 name by name
  (`tools/bench/idl.js` lists every interface of a window with its members, their kinds, lengths, order and
  flags; `tests/chromium.idl` is Chromium 159's answer, `tests/ambitious.idl` ours): 696 of 939 interfaces are not
  there, and of the objects that are, a `div` lacks 105 of 372 members, the document 99 of 302, a text node 29 of
  81, an `input` 39 of its own 61, an `img` 23 of 28, a `MouseEvent` 8 of 53, the window 63 of its own 235 beside
  the interfaces. What a style sheet may say was measured the same day by a sweep: of 335 properties, each with 721
  kinds of value and 966 keywords, Chromium takes 46,857 pairs; 3,835 of them are refused here, 4,880 are written and
  22,571 computed otherwise. **The order goes by use**, by the share of page loads Chrome counts for a feature
  (chromestatus.com, 2026-12-21). `tools/bench/used.html` asks for the 132 script features most pages run into, each
  with its share, and for 30 that have no counter: Chromium has them all, Ambitious 52 and 11 (50.0% of the use
  counted; 47 and 8 before the interface table). Each package of the scripts' adds its members to the one table of
  12at's first item (how: the head of `src/script/idl.h`).

  What scripts use, in this order:
  - **12bw a script sees the page as far as the parser has read it** (being built): 67% of page loads have a script
    the parser stops for, 31% one in the page's own text. Today every script finds the whole page there (an element
    below the script, `document.body` in the head, a `MutationObserver` that never sees the page come). With it the
    custom elements the parser makes (`customElements.define` 21%): their constructors run before the element has
    attributes, children or a parent, and every reaction waits in its element's own queue. Then **12bx**: what
    `document.write` writes goes through the page's own parser, a written external script holds it back;
  - **12bv names** (next, on the same branch): elements as names of the window (`<div id=menu>`: `menu`, 10.4%) and of
    the document (3.8%), `getElementById` by an index, the console's nineteen missing methods (each call throws now);
  - **12bo apps drawn in the browser, and a page's text** (being built, for an agent
    that reads pages through Ambitious; CORS is done, above): `<base href>`, `URL` and
    `document.location`, the namespaced methods SVG is drawn with, `innerText` as rendered and the command
    `ambitious text PAGE`, documents of plain text. Measured on 2026-12-23, words drawn of those Chromium draws:
    react.dev 977 of 983, nextjs.org/docs 548 of 548, MUI's guide 387 of 412 (rendered on their servers); React's
    TodoMVC 14 of 105, a React shop 0 of 299, docsify 0 of 651 (drawn by scripts, which stop at `URL`,
    `document.location` or `IntersectionObserver`); React 19 from a module CDN 0 of 22, then 22 of 22 with CORS,
    and a React 18 page whose `fetch` asks another host 45 of 49, then 49;
  - **12at the core platform**: item 1, the interfaces, is done (above); of item 2 `EventTarget`, `DOMException` and
    `AbortController` (55%) are done (above), and every event's constructor, `on*` handlers, `ErrorEvent`,
    `unhandledrejection` being built; item 3, `document.cookie` (78%), `performance`'s entries (66%) and `timing`
    (56%), `requestIdleCallback` (57%), `navigator.sendBeacon` (53%), random values (49%), `getRootNode` (45%),
    `Blob` and `File` (42%), `URLSearchParams` (24%), `structuredClone` (21%), `atob`, `CSS.supports`;
  - **12ax observers**: `IntersectionObserver` (56%), `ResizeObserver` (48%), Web Animations (12%); **12aw messages and
    workers**: `MessageChannel` (57%), `BroadcastChannel` (27%), `Worker` (21%);
  - **12au the DOM's tree**: `createElementNS`, fragments, a template's `content` (41%), further documents, `Attr`,
    ranges and the selection, walkers, XPath, `DOMParser` (22%), `XMLSerializer`;
  - **12bl the elements' own members**: some 600 reflected attributes, links, images a script makes, tables,
    ARIA, the media elements (39%); **12bm forms**: `select`, fields' values and selections, `dialog`, popover,
    `innerText` (41%), scrolling (59%);
  - **12ay canvas 2D** (50%) with `Path2D`, `ImageData`, `OffscreenCanvas` and the geometry interfaces;
  - **12bp what a browser refuses**: `Content-Security-Policy`, `X-Frame-Options`, `nosniff`, `integrity`, mixed
    content, Chromium's 19 redirects, a limit on a script's time and memory (`docs/security.md`);
  - **12bb fonts**: `document.fonts` (32%, undefined here: a page that waits for `document.fonts.ready` stops),
    `FontFace` (11%), preloaded fonts (14%);
  - then 12ba IndexedDB (27%) and caches (20%), 12ar Web Crypto (24%), 12av streams (18%), 12az `WebSocket` (11%) and
    `EventSource`, 12bc `Temporal` (7%), 12as WebAssembly (7%; its official tests are ready to run: node 22's V8 passes
    36,846), 12bn the SVG DOM and CSS Typed OM.

  What style sheets use, beside them:
  - **12bt what a sheet may say** (being built; its media queries and its units are done, above): the
    pseudo-classes the matcher does not know (`:dir()` 16%, `:read-only` 6%, `:defined` 4%), CSS Values 4's math,
    `env()` (18%), `attr()` with a type, `if()`, `-webkit-fill-available` (14%), one check of values;
  - **12bs today's colours and images**: `oklch()`, `lab()`, `color()`, `color-mix()` (26%), relative colours (13%),
    gradients in every colour space, conic and prefixed ones, `image-set()`;
  - **12bh** a computed value for every property, layout's and interaction's first; **12bi** text and fonts; **12bq**
    `zoom`, containment, columns, `shape-outside`; **12br** blending, `border-image`, `background-attachment`,
    `accent-color`, `corner-shape`; **12bk** what Chromium 159 changed since 153; **12bj** anchors (10%), scroll-driven
    animations and view transitions (11%).

  Of JavaScript: **12bu the language as Chromium's V8 has it**. Of the 3,117 names under the language's own built-ins in
  Chromium 159, 1,283 were missing here before 12bf (`Temporal`'s 727 and WebAssembly's 100 among them) and 145 had
  other flags or lengths: `RegExp.$1` and its kin, constants that can be overwritten (`Math.PI`), `Promise.try`,
  `Float16Array`, `Uint8Array.fromBase64`, `using` with its stacks, `Intl.DurationFormat`. The language's official tests
  (test262, all 52,505 of them, 2026-12-23): 39,119 passed here before 12bf; half of the others are `Temporal`'s; of the
  rest 5,089 pass in Chromium 159. Few causes made most of them, some gone with 12bf (an anonymous function as a
  pattern's or a parameter's default had no name, 851; functions in blocks, 407; `Array.fromAsync`); the others are
  12bu's work: built-in functions that `new` takes (440), `using` and its stacks (354), `Intl` (360), `Array.prototype`
  on array-likes with effects (291), typed arrays that shrink meanwhile (243), iterator helpers (205), early errors not
  raised (184).
  `tests/js` follows node 22, a page sees Chromium: where the two differ, Chromium is right.
- **The toolchain's findings** are cicilang's and cocolog's to fix, upstream;
  their workarounds stay until then.

---

## 8. Testing and the gates

`make test` runs these, in order, and stops at the first red:

1. **contract**: the validator over `contracts/` and `tests/contract/bad_*`.
2. **gen**: generated outputs against `tests/golden/`.
3. **exec**: cicilang-built test programs; each prints lines compared with
   `.expect`.
4. **safe**: programs cicilang must refuse; each `.expect` holds the
   expected diagnostic.
5. **reason**: snapshots → queries → expected answers.
6. **integ**: full loops through the `ambitious` binary.
7. **Later phases' suites** (html, css, render, net), each added with its
   phase.

Every cocolog run in the gates has a time cap and a memory cap, as
cicilang's own gates do. A cicilang diagnostic is matched by its stable part
(the error kind and the name), not by the whole line.

`make bench` is the performance gate, outside `make test` (§11). It compares
Ambitious with Chromium page by page, and it compares the JavaScript suite
with V8 and QuickJS. A performance change is done when every row it targets is
won.

---

## 9. Status

| Phase | State |
|---|---|
| 0 Toolchain | **done**: `toolchain/`; `check.sh` GREEN; report with 13 findings (the 9th: builds name their target, so the code runs under valgrind and on other machines) |
| 1 Contract | **done**: `docs/contract.md`, `contracts/dom.pl`, the validator; contract gate GREEN (32 refusals) |
| 2 Macro integration | **done**: `include/amb.pl` and `prolog/amb/gen_c.pl` make the DOM's C from its contract; gen gate (goldens) and exec gate GREEN, valgrind clean |
| 3 DOM vertical slice | **done, the first milestone**: each §6.3 criterion has a passing test (the table in Phase 3); `bin/ambitious loop` runs the whole loop; `make test` GREEN |
| 4 HTML parsing | **done, first slice**: the WHATWG tokenizer (every state, the 2,231 named references) and tree builder (the insertion modes, adoption agency, foster parenting, fragments) over `contracts/html.pl`. html5lib tree construction: **1,374 of 1,721 cases run pass (79.8%)**; every failure is foreign content (218), template contents (109) or the 2025 select rules (20). Parse errors are facts |
| 5 CSS | **done, first slice**: `contracts/css.pl` and `src/css/css.c`. It covers sheets (comments, strings, `@media` against an 800x600 viewport), Selectors 4 (attribute operators, the structural pseudo-classes, `:nth-*()`, `:not`, `:is`, `:where`) with their specificity, and the cascade (origin, importance, the style attribute, specificity, order). It also covers inheritance, the global keywords, presentational hints, and 26 computed properties with the shorthands that set them. Each computed value is a fact with its winning declaration. `css_explain/3` says why, `css_lost/4` names the cascade step at which each loser lost, and contrast and unused rules are diagnostics. `tests/exec/css_cascade` (120 cases, valgrind clean) and `tests/integ/style` |
| 6 Layout and rendering | **done, first slice**: `contracts/layout.pl`, `src/layout/layout.c`, `src/paint/`. Block layout covers CSS 2.1 widths, auto margins, max-width, box-sizing, and margins collapsed between siblings, through parents and through empty boxes. Inline layout covers the white-space modes, line breaking, baselines, left/right/centre/justify and inline backgrounds. Also: inline-blocks shrunk to fit, replaced elements, tables in automatic layout (colspan, cells centred), and list markers. Text is set in six DejaVu faces from outlines (`tools/gen-font.py`), rasterized by exact area coverage, and drawn into a PNG by the painter's own deflate. `ambitious render`. Every box has a width explanation that reaches the CSS rule behind a declared width; facts answer hit-testing and overflow. `tests/exec/layout_boxes` (valgrind clean) and `tests/integ/render`, which pins three pages' pixel checksums; `tests/golden/render/` holds their PNGs |
| 7 Networking | **done, first slice**: `contracts/net.pl` and `src/net/net.c`. URLs follow a WHATWG subset: `tests/exec/net_url` resolves all of RFC 3986's §5.4 examples. Fetching covers `file:`, `data:` and HTTP/1.1 (Content-Length, chunked, redirects bounded at five, relative Location). A page's stylesheets, images and scripts are fetched once each, with the element and page that asked; a page served over `http:` may not read `file:` (decided in C). Linked sheets join the cascade in document order. Images take their intrinsic size from their headers (PNG, GIF, JPEG), and PNGs are decoded and drawn (`src/paint/image.c`, its own inflate; `tests/exec/png_decode`: 19 fixtures whose pixels are known independently). Facts cover resources, origins, who asked and redirects; the rules give the dependency graph, cross-origin resources and failures. `tests/integ/net` serves a page of many parts from a local server: the gate |
| 8 JavaScript | **built** (redesigned by the benchmark, §11): an engine of Ambitious's own in cicilang (NaN-boxed values, shapes with inline caches, stack bytecode) in place of embedded QuickJS; `tests/js` checks it line by line against V8, and the suite is faster than QuickJS on 8 of 8 workloads. The `script` module runs a page's scripts, events and timers through DOM bindings whose every change is a DOM operation; its facts and rules find uncaught errors, unsettled timers and click listeners a keyboard cannot reach. The interop page's console is Chromium's line for line; the scripted page wins its rows against Chromium |
| 9 Accessibility and devtools | **done, first slice**: `contracts/a11y.pl` and `src/a11y/a11y.c` build the accessibility tree: HTML-AAM roles, role attributes (unknown ones recorded), and accessible names with their source (aria-labelledby, aria-label, alt, label, caption, legend, content, value, title, placeholder). Hidden content is left out, and every ID reference is kept with its target. The rules find missing names, broken references, heading jumps, nested interactive controls, duplicate ids and unknown roles, and explain each name. `ambitious inspect PAGE [--query|--why GOAL]` shows the page, its resources, the tree and every module's diagnostics. `tests/integ/a11y` is the gate: a fixture with every kind of fault, each found with its node and its rule |
| 10 Persistence | **done, first slice**: `prolog/amb/profile.pl` keeps the profile in a cocolog store. `--profile DIR` (or AMB_PROFILE) uses `--embed DIR`, ZiguratIP's MVCC store, from one run to the next; `--private` uses `--local`, memory for the run alone; with neither, nothing is kept. The keeper writes six kinds of fact (visits, bookmarks, permissions, preferences, sessions, retention) from named commands. A profile query is checked read-only before it runs. Retention is applied at each opening; forgetting removes what it names (a URL, a site, a time on). A site's permissions reach C as the kinds the loader may not fetch. `tests/integ/profile` is the gate: written by one process and read by the next, a private session leaving the profile's files byte-identical, forgetting, retention, permissions, and the reasoner unable to see the profile |
| 11 Hardening | **done, first pass**: `docs/performance.md`, `docs/security.md` and `docs/limitations.md` are the gate's measured numbers and documented limitations. `ambitious bench` times each stage and the reasoner. Units are built at `-O2` (2.9x faster, pixels unchanged). The reasoner keys handle facts by integer (on 21 MB, `advise` went from 77 s to 11 s) and streams snapshots past cocolog's 16 MiB read. The audit fixed three crashes, now `tests/exec/hostile`: 100,000-deep markup, 20,000-deep `:is()`, and backtracking descendant chains. `tests/exec/fuzz_pipeline`: 60 hostile documents through the whole pipeline under valgrind |
| 12 The limitations | **in progress**: the packages 12a-12y merged, each with its own files and gate |
| Benchmark | **48 of 48 rows won against Chromium 1243** (§11, `docs/benchmark.md`; the first run won 38). Each lost row changed the implementation, as §11 says: compiled and bucketed selectors, shared computed styles, a streamed snapshot of a third the size, opaque fills by rows. Now **64 of 64**, the scripted page's scripts and its click among them; the JavaScript suite 8 of 8 against QuickJS |

## 10. Risks

- **Speed against a production engine.** §11 holds Ambitious to winning the
  benchmark. A row it loses changes the implementation before more is built
  on it, and a row it cannot win, such as a JIT's, is named rather than
  hidden.
- **The compiler on a large program.** cicilang is proven on fixtures and
  ccllib, not yet on a codebase of this size. Mitigations: small units, a
  compile after each step, and each defect cut to a reduction and recorded
  as a finding for cicilang's owner. Ambitious never edits its neighbours.
- **The check's strictness.** It is met by design (handles, arenas,
  short-lived borrows) rather than worked around.
- **Build time.** Units stay small, and cicilang's IR cache serves
  unchanged ones.
- **No ccllib string.** Byte pools and spans until the string module lands.
- **JavaScript.** A large independent effort, kept behind its boundary in
  Phase 8.

---

## 11. Performance against a reference engine

**The rule.** Ambitious is measured against a production engine on the same
box, and it must win. A row of the comparison that Ambitious loses changes the
implementation, here in the plan, before more is built on it. `make bench`
(`tools/bench/compare.py`) runs the comparison. `docs/benchmark.md` holds its
latest run. The comparison is not part of `make test`, because it needs the
reference engine and takes minutes. It is the gate of every performance
change.

**The reference.** Chromium 1243 (Playwright's headless shell), on the same
pages, in an 800x600 viewport at scale 1:
- **Its stages** are the durations of its own trace events: ParseHTML; then
  UpdateLayoutTree and ParseAuthorStyleSheet; Layout; and PrePaint, Paint and
  Layerize, with the raster threads' RasterTask.
- **Its whole loads** are timed from outside. *Warm*: one browser, each load
  starting from `about:blank`, through the load event and a forced layout,
  then a full-page PNG. *Cold*: a browser launched for the page.
- **Diagnostics**: axe-core 4.14.0, injected into the loaded page and run.
- **JavaScript**: `tools/bench/js/suite.js` on V8 (node 22), on V8
  `--jitless`, and on QuickJS 2021-03-27, built from its source with clang -O2.
  QuickJS is the engine Phase 8 had planned to embed.

**The first run.** Ambitious was faster in 38 of 48 rows:
- It won parse on every page (1.2–6.9x).
- It won layout on 5 of the 6 pages (6.2x at 16,000 nodes).
- It won paint and raster on 5 of 6 (7.8x at 16,000 nodes).
- It won every whole load but one, warm and cold (cold to PNG, 6–8x on small
  pages).
- It won diagnostics on the four small pages (1.2–2.1x).

It lost these:
1. Style on 5 of the 6 pages: 1.3x on news.html, up to 8.3x at 16,000 nodes
   (131.8 ms against 15.9 ms).
2. Warm, laid out, at 16,000 nodes: 172.6 ms against 88.5 ms. This follows
   from loss 1.
3. Diagnostics at scale: 950 ms against 415 ms at 1,600 nodes, and 11.5 s
   against 2.1 s at 16,000 nodes.
4. Paint and raster on news.html: 4.0 ms against 3.0 ms.
5. JavaScript, which Ambitious did not have.

**What each loss changed:**

| lost | measured cause | the implementation now |
|---|---|---|
| style | callgrind, large page: selector text split and matched anew for every rule against every element is 48% of the run (`css_split` 23%, `css_parts_match` 25%); each computed value's text written by `snprintf`, 7% | **Compiled selectors.** Each selector is compiled once per sheet into compounds: type, id and classes as interned atoms; attribute tests; pseudo-classes with their arguments parsed; combinators right to left. **Rule buckets.** Rules are bucketed by their rightmost compound's id, else a class, else the type, else universal, so an element meets only its own buckets' rules. **An ancestor filter.** A Bloom filter of the ancestors' ids, classes and types rejects descendant and child chains before the exact walk. Values' texts get a formatter of their own. Target: under Chromium's style time on every page |
| warm, laid out | the cascade, as above; layout's `lay_style_of` searching all computed values, 11% | the cascade as above; each node's computed values found by an index |
| diagnostics | the reasoner reads at 27 µs a fact. It holds each line as a string and parses it again, finds its declaration by a list scan, checks its shapes through `=..` and `call`, and holds every line and fact in lists. cocolog itself reads and asserts at 3.8 µs a fact with `read_term/3` | **A streamed snapshot.** `read_term/3` reads the file. The data is still never consulted: no directive runs, and only the shapes of declared facts are accepted. Each fact is checked against a declaration indexed by its predicate and stored as it is read. Target: under axe-core's time on every page |
| paint on a small page | opaque fills written a pixel at a time through checked indexing (`pt_fill`, 11% of the run) | opaque fills written a row at a time; the canvas cleared in one fill |
| JavaScript | not built | Phase 8 as revised: an engine of Ambitious's own, in cicilang, built to be measured (Phase 8) |

**The latest run** (`docs/benchmark.md`): Ambitious is faster in **48 of 48
rows**. The cascade had first been made 3x faster by splitting each selector
once, bucketing the rules and adding the ancestor filter. That still lost to
Chromium at 16,000 nodes, so two further changes followed:
- **Shared computed styles.** An element's values depend only on its matched
  rules and its parent's values, as in Blink's matched-properties cache. So
  elements with the same matched rules under parents of one style share one
  style, recorded once.
- **The CSS facts follow the styles.** The snapshot carries `css_style_of/2`,
  each style's declared values (`css_style_declared/4`, `css_style_won/3`,
  `css_style_rgba/3`) and the initial values (`css_initial/2`). The rules
  derive `css_computed/4`, `css_rgba/3`, `css_declared/4` and `css_won/3`,
  which answer as the facts did.

The results on the 16,000-node page:
- style: 131.8 ms to 4.5 ms, against Chromium's 15.1;
- the snapshot: 408,681 facts to 147,006;
- diagnostics: 11.5 s to 1.1 s, against axe-core's 2.1 s.

**The JavaScript rows.** V8's JIT runs the suite's loops, calls and closures
3–10x faster than either interpreter. V8 without its JIT and QuickJS are
within 1–2x of each other. No interpreter wins a JIT's rows. A JIT needs
memory that is written and then executed, which the safe part cannot express,
so those rows are reported, not targeted. The rows Phase 8 must win are
QuickJS's, the engine it replaces, and Chromium's on scripted pages: a list
built by script, and a click handled and drawn again.

**The JavaScript rows, Phase 8a** (`docs/benchmark.md`). The engine's first
correct run lost four of QuickJS's rows: loop 275 ms against 117, fib 22.5
against 6.4, closures 146 against 51, and arrays 41.8 against 24.2. Callgrind
put each loss in the interpreter:

| lost | measured cause | the engine now |
|---|---|---|
| fib, closures | about 480 instructions a call. Each instruction's dispatch cost 9 to 14 of them, plus the exception check after it, and a comparison's jump was decoded from its operands | a comparison and its jump in one instruction, one per relation; a local's own compare-and-jump, arithmetic and return; calls without `this` (CALL0); a closure's frame built in place; simple instructions skip the exception check; a switch with no range check |
| loop | the remainder computed by `fmod` and `trunc`, which are library calls on the generic CPU; the loop's own jump | integers' remainder by integer division; loops test at their foot |
| arrays | a native's callback took about 330 instructions to enter; `a.push`'s cache never filled for an array | callbacks enter through `js_call`'s own frame, read through borrows; arrays' named properties cached |

The latest run is faster than QuickJS on **8 of 8** workloads: 1.2x on arrays
and 1.3x on closures, up to 2.4x on objects. It is also faster than V8's
interpreter on loop, fib, objects, classes and closures.

**The scripted page, Phase 8b.** `tools/gen-scripted-page.py` writes a page whose
script builds a list of 2,000 items, and whose button's click puts every item on
sale. Two rows were added to the comparison:
- **the scripts, as a stage**: Ambitious's scripts stage against Chromium's
  traced `EvaluateScript` and `FunctionCall`;
- **a click handled and drawn again**: Ambitious's click, cascade, layout and
  viewport paint against Chromium's traced dispatch and the frame it draws.

At the first measure the click came out even, 60.9 ms against 60.8. Paint
redrew the whole page, 44,000 pixels tall, where Chromium rasterizes the tiles
on screen. The painter now draws a window of the page (`amb_paint_view`), the
viewport a click is seen in. The latest run (`docs/benchmark.md`) wins **64 of
64** comparisons. On the scripted page:
- the scripts: 5.1 ms against 15.9;
- the click, drawn again: 19.4 ms against 57.6;
- warm, laid out: 16.7 ms against 111.0.
