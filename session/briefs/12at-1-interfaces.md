# 12at, item 1: the interfaces

A page sees the Web's interfaces as Chromium's bindings make them: each interface an object with its parent, its
prototype's attributes real accessors, its methods, its constants, its `Symbol.toStringTag`; a host object's own
properties and a class's members found before an interface's. No new features: what Ambitious implements today, moved
into one table. Five packages wait for this one and each will add members to the table, so it lands first, alone, and as
soon as it is right; and adding a member must be one line in the table and one case in a unit's C.

## What is there
- The engine (`src/js/vm.c`): `js_obj_get`, `js_proto_set`, `js_set_*`, `js_has` ask the page first for every
  `JK_HOST` object (`js_host_get`, `js_host_set`), then look at its shape and up its prototypes; `js_get_ic` never
  caches a host receiver. `js_get_own`, `js_own_keys`, `js_define`, `js_delete` do not ask the page.
- The page (`src/script/`): `host.h` has the kinds (`HK_*`), prototypes (`HP_*`) and each unit's range of native
  numbers. `script.c`: `sh_ready` makes the prototypes and their methods (`sh_method`, `sh_interface`); `sh_node_get` and
  `sh_host_set` are switches over the host's names (`HA_*`) that answer a node's attributes; `sh_host_call` the methods.
  `input.c`, `observe.c`, `custom.c`, `window.c`, `frames.c`, `cssom.c`, `fetch.c` have their own of each.
  `custom.c`'s `sc_ifaces_on` makes the HTML element interfaces when a script first names one.
- The measure: `tests/chromium.idl`, all 939 lines of what Chromium 159's window shows (interfaces, parents, constructors,
  statics, members in order, their kinds, lengths and unusual flags), made by `tools/bench/idl.js`; `node
  tools/bench/idl.js -a > OURS` is the same dump of Ambitious, `-d tests/chromium.idl OURS [NAME...]` the difference. Read
  the tool's header first.

## What is wrong, measured
`/tmp/claude-0/s/892025117140/scratchpad/inv/shadow.html` is a page of these; run it in both (`tools/bench/console.js`, and
`sh bin/ambitious script PAGE`). Every line must become Chromium's:
- `Object.getOwnPropertyDescriptor(Node.prototype, 'firstChild')` is undefined; React reads `value`'s from
  `HTMLInputElement.prototype`, Svelte 5 `firstChild`'s and `nextSibling`'s at start-up, zone.js and DOMPurify many;
- **an own property on a node is ignored** (React defines `value` on each input it tracks), and **a class's own accessor is
  bypassed**: a custom element with `get title()`, `get value()`, `get hidden()`, `get textContent()` gets the built-in one;
- a patched prototype changes nothing; `Object.setPrototypeOf(element, p)` neither;
- `Object.prototype.toString.call(document.createElement('div'))` is `[object Object]`; `'onclick' in el` and `for (k in el)`
  know little; `EventTarget` and `Window` do not exist; `Object.getPrototypeOf(HTMLElement)` is not `Element`;
- members on the wrong interface: `assign`, `assignedNodes`, `submit`, `reset`, `sheet`, `checkValidity`, ... on `Element`;
  a visible `iface` static on every element interface; events' and collections' lengths and constructors.

## The recommended shape
Deviate where the code or a measurement says so, and say why in PLAN.md.

1. **One source, in cocolog, the names only.** Facts in `src/script/idl/*.pl` (one file an area: nodes, elements, events,
   window, cssom, fetch, ...: packages then touch different files), each saying which members of an interface Ambitious
   has and which C case answers each. The kind of a member, whether it can be set, its length, its place in the order, the parent, the
   constructor's length and the constants are taken from `tests/chromium.idl` by the generator, `tools/gen-idl.pl`
   (cocolog, as `tools/gen-bidi.pl`), which refuses a name that Chromium's interface has not. So the table can never claim
   more than Chromium has nor be wrong about a kind, and what is not implemented is not there (feature detection stays
   honest). Its output, one C file of static tables, is committed and checked for being current, as the other
   generated files are. A member whose behaviour is only partly there is listed; one that would be a stub is not.
2. **Lookup order** (Web IDL's): an object's indexed and named properties where its interface has them (a form's and the
   document's named ones override, a collection's do not shadow); then its own properties in its shape; then up the
   prototype chain, where an interface's prototype serves its own members and any other object (a class's prototype) its own.
   The fast path stays: a node whose prototype is an interface's untouched one and whose shape holds nothing own goes to
   today's switch at once.
3. **Prototypes made lazily, whole when looked at.** Making some 3,000 function objects a page is not acceptable. An
   interface's prototype serves reads through the table without a function object; the first reflective look (own keys, a
   descriptor, a definition or a deletion on it) makes all its properties, in order, with Web IDL's flags; from then on, once a
   script has changed one, reads go the ordinary way. The accessor functions are V8's: named `get firstChild` and
   `set textContent`, lengths 0 and 1, `[native code]`, the same function each time.
4. **The checks in one place**, from the table: a receiver of the wrong interface is `TypeError: Illegal invocation`; too few arguments
   `Failed to execute 'appendChild' on 'Node': 1 argument required, but only 0 present.`; an interface called or
   constructed where it cannot be: Chromium's words (`Failed to construct 'Node': Illegal constructor`, `Please use the 'new'
   operator, this DOM object constructor cannot be called as a function.`); a write to a read-only attribute: nothing in
   sloppy code, `Cannot set property firstChild of #<Node> which has only a getter` in strict code. What a member then does with
   its arguments stays where it is.
5. **Interface objects** on the window, made when first named, all of them when the window's own keys are asked: name, length,
   `prototype`'s flags, the parent as their prototype, statics, constants on both sides. An instance's prototype is its own
   interface's: `HTMLDivElement`, `HTMLUnknownElement`, `SVGPathElement`, `Text`, `Comment`, `HTMLDocument`, `HTMLCollection`,
   `MouseEvent`, `CSSStyleDeclaration`, ...: `constructor.name`, `instanceof` and `toString` follow. `CSSStyleProperties` etc.: as the dump has them.
6. **The window**: its attributes own accessors of the global object (`Object.getOwnPropertyDescriptor(window,
   'innerWidth')`), `Window.prototype`, `EventTarget`'s methods from the chain; the replaceable ones (`window.name`,
   `self`, `length`, `event`, ...) as Chromium has them. A script's own `var name`, `var status`, `function close()` behave as in Chromium.
7. **For the packages that follow**: a short text at the head of the table's header, how to add a member, an interface, a
   native; numbers for natives that new units can take without touching each other's; a place in the table for attributes that
   only reflect a content attribute (type, name, default), which another package will fill.

## What must hold
- Speed. Before you start, write a page that times a million each of: `node.firstChild`, `node.nextSibling` over a tree,
  `el.id`, `el.className = s`, `el.textContent = s`, `document.getElementById`, `el.appendChild`, `el.classList.add`, `event.type`,
  `window.innerWidth`, a global function's call; and the time and instructions a page's set-up takes (`docs/performance.md`
  says how the scripted page is measured). None may be slower after; set-up should fall, as most methods are no longer made.
  A cache for host receivers (methods found on `Node.prototype`, four steps up) is worth having if it is safe.
- The collector's gates (`tests/integ/script-gc.sh`, a collection at every chance) and valgrind stay clean.
- Every existing fixture's answer stays (they are Chromium's), and `tests/js` (the engine alone) is untouched.
- Another agent is changing how the interpreter calls natives and records positions (`src/js/vm.c`, `src/js/builtins.c`): keep your changes
  there small and local, so that the two merge.

## The gates
- `tests/integ/idl.sh`: our dump against a stored one of ours, and against `tests/chromium.idl`: nothing beyond Chromium's,
  nothing of another kind, order or flag, but for a short list with a reason each. (The gate must not need node if the
  other gates do not: store the dump's page.) Print the counts: interfaces and members there, of how many.
- The page above as a fixture, and more of your own: each kind of object's chain and tag, own properties and class
  members against each kind of built-in (attribute, method, handler, reflected), patched prototypes, `for...in`, proxies of
  elements, `Object.create(element)`, `Reflect.get` with receivers, frozen and sealed nodes, iframes' windows, custom elements with customised
  built-ins, symbols, JSON.
- Real libraries, from npm (in a directory of the scratchpad, not in the repository): React 19, Vue 3, Svelte 5, Preact, lit,
  jQuery 4, zone.js, DOMPurify, Alpine, htmx, Stimulus: a small page each that mounts, updates and prints; note which run as in
  Chromium, which do not and what each one lacks: the missing members go, as a list by library, into PLAN.md's 12at entry for the packages that follow.
