S='/tmp/claude-0/s/892025117140/scratchpad/'; R='/home/user/Ambitious/'
def rd(f): return open(R+f).read()
def wr(f,t): open(R+f,'w').write(t)
# ---- the plan
p=rd('PLAN.md')
a=p.index('- **Packages to come.**'); b=p.index("- **The toolchain's findings** are cicilang's and cocolog's to fix")
new='''- **Packages to come.** What a page's scripts find missing was measured on 2026-12-23 name by name
  (`tools/bench/idl.js` lists every interface of a window with its members, their kinds, lengths, order and
  flags; `tests/chromium.idl` is Chromium 159's answer, `tests/ambitious.idl` ours): 702 of 939 interfaces are not
  there, and of the objects that are, a `div` lacks 105 of 372 members, the document 99 of 302, a text node 29 of
  81, an `input` 39 of its own 61, an `img` 23 of 28, a `MouseEvent` 11 of 53, the window 64 of its own 235 beside
  the interfaces. What a style sheet may say was measured the same day by a sweep: of 335 properties, each with 721
  kinds of value and 966 keywords, Chromium takes 46,857 pairs; 3,835 of them are refused here, 4,880 are written and
  22,571 computed otherwise. **The order goes by use**, by the share of page loads Chrome counts for a feature
  (chromestatus.com, 2026-12-21). `tools/bench/used.html` asks for the 132 script features most pages run into, each
  with its share, and for 30 that have no counter: Chromium has them all, Ambitious @N@. Each package of the scripts'
  adds its members to the one table of 12at's first item (how: the head of `src/script/idl.h`).

  What scripts use, in this order:
  - **12bo apps drawn in the browser, and a page's text** (being built, for an agent
    that reads pages through Ambitious; CORS is done, above): `<base href>`, `URL` and
    `document.location`, the namespaced methods SVG is drawn with, `innerText` as rendered and the command
    `ambitious text PAGE`, documents of plain text. Measured on 2026-12-23, words drawn of those Chromium draws:
    react.dev 977 of 983, nextjs.org/docs 548 of 548, MUI's guide 387 of 412 (rendered on their servers); React's
    TodoMVC 14 of 105, a React shop 0 of 299, docsify 0 of 651 (drawn by scripts, which stop at `URL`,
    `document.location` or `IntersectionObserver`); React 19 from a module CDN 0 of 22, then 22 of 22 with CORS,
    and a React 18 page whose `fetch` asks another host 45 of 49, then 49;
  - **12at the core platform**: item 1, the interfaces, is done (above) but for `fetch`'s five, which join the
    table now that 12bo's permissions are in; item 2, events (`EventTarget`, every event's constructor, `on*` handlers,
    `ErrorEvent`, `unhandledrejection`), `DOMException`, `AbortController` (55%); item 3, `document.cookie` (78%),
    `performance`'s entries (66%) and `timing` (56%), `requestIdleCallback` (57%), `navigator.sendBeacon` (53%), random
    values (49%), `getRootNode` (45%), `Blob` and `File` (42%), `URLSearchParams` (24%), `structuredClone` (21%),
    `atob`, `CSS.supports`;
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
  - then 12ba IndexedDB (27%) and caches (20%), 12ar Web Crypto (24%), 12av streams (18%), 12az `WebSocket` (11%) and
    `EventSource`, 12bb `FontFace` (11%), 12bc `Temporal` (7%), 12as WebAssembly (7%), 12bn the SVG DOM and CSS Typed OM.

  What style sheets use, beside them:
  - **12be's tables** (being built);
  - **12bt what a sheet may say** (being built): one evaluator of media queries (`rem`, ranges, `or`: a page made with
    Tailwind or Bootstrap has its telephone layout here without them), `ch`, `ex`, `lh` and their kin, the
    pseudo-classes the matcher does not know (`:dir()` 16%, `:read-only` 6%, `:defined` 4%), CSS Values 4's math,
    `env()` (18%), `attr()` with a type, `if()`, `-webkit-fill-available` (14%), one check of values;
  - **12bs today's colours and images**: `oklch()`, `lab()`, `color()`, `color-mix()` (26%), relative colours (13%),
    gradients in every colour space, conic and prefixed ones, `image-set()`;
  - **12bh** a computed value for every property, layout's and interaction's first; **12bi** text and fonts; **12bq**
    `zoom`, containment, columns, `shape-outside`; **12br** blending, `border-image`, `background-attachment`,
    `accent-color`, `corner-shape`; **12bk** what Chromium 159 changed since 153; **12bj** anchors (10%), scroll-driven
    animations and view transitions (11%).

  Of JavaScript: 12bf errors' stacks (`Error.captureStackTrace` 21%) and deep recursion (being built), V8's newer
  built-ins (`Float16Array`, `DisposableStack`, `SuppressedError`).
'''
wr('PLAN.md',p[:a]+new+p[b:])
# ---- the limitations: a row of its own, which the packages that close it take away
l=rd('docs/limitations.md').split('\n')
i=[k for k,x in enumerate(l) if x.startswith('| CSS (`src/css/`)')]; assert len(i)==1
row='''| CSS: conditions, units, colours and images (measured on 2026-12-23 against Chromium 159, 335 properties with 721 kinds of value each and 178 media queries; Phase 12bt and 12bs close it) | of media queries, in `@media`, an `@import` and a `media` attribute: a length in `rem`, a range (`width >= 40rem`), `or`, parentheses within parentheses, a feature alone (`(width)`), `aspect-ratio`, `resolution`, `device-width`, `hover: hover`, `pointer: fine`, `update` and their like hold of nothing, so that a page made with Tailwind or Bootstrap has its telephone layout here (`matchMedia` has an evaluator of its own, right but for the device's features and lists that do not parse); of units: `ch` and `ex` are half an em, not the font's own, and `lh`, `rlh`, `cap`, `ic`, the root font's `rch`, `rex`, `rcap`, `ric`, and the viewport's `vi`, `vb`, `svmin` and their like are refused, the declaration with them; refused too: every function of CSS Values 4's but `calc()`, `min()`, `max()` and `clamp()` (`round()`, `mod()`, `sin()`, `pow()` ...), `env()`, `attr()` with a type, `if()`, `sibling-index()`, `-webkit-fill-available` and `stretch`, `overflow: overlay`; every colour function newer than `hwb()`: `lab()`, `lch()`, `oklab()`, `oklch()`, `color()`, `color-mix()`, a colour from another (`rgb(from red r g b / 50%)`), `contrast-color()`; of images: `conic-gradient()`, a gradient in a named colour space (`in oklch`), the prefixed ones (`-webkit-linear-gradient()`, `-webkit-gradient()`), `image-set()`, `cross-fade()`; an element's `style` keeps, and reads back, a value `@supports` and the cascade refuse (`backface-visibility: 1px`); and of the 46,857 pairs of property and value Chromium takes, `getComputedStyle` answers 22,571 otherwise, most of them properties the cascade does not compute (`""`; Phase 12bh) |'''
l.insert(i[0]+1,row); wr('docs/limitations.md','\n'.join(l))
# ---- the toolchain's findings
f=open(S+'findings-48-49.md').read()
assert f.count('@OBJECTS@')==1
f=f.replace("""decide kept until one is made. @OBJECTS@""","""decide kept until one is made. All 52 units give the same objects with it, byte for byte.""")
r=rd('toolchain/REPORT.md'); assert r.rstrip().endswith('byte for byte.') and '\n48. **' not in r
wr('toolchain/REPORT.md',r.rstrip('\n')+'\n\n'+f.strip('\n')+'\n')
import shutil
for n in ('48','49'): shutil.copyfile(S+f'cicilang-{n}.patch',R+f'toolchain/cicilang-{n}.patch')
shutil.copyfile(S+'next/tools/bench/used.html',R+'tools/bench/used.html')
print('written')
