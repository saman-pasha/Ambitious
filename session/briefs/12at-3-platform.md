# 12at, item 3: the platform's small and basic interfaces

Needs item 1 (the interface table) on `main`: read the head of its header, then add your members there. `tests/chromium.idl` has every interface, member, length and flag. Put each area into a small C file of its own under `src/script/`.

**The measure.** `sh bin/ambitious script tools/bench/used.html` asks for the 132 script features most page loads run into, each with the share Chrome counts for it, and for 30 it does not count: Chromium has all, `main` on 2026-12-23 47 (46.8% by use) and 8.
Print it before and after each item. A feature every engine has (Firefox and Safari too) is worth more than its share, for pages call it without asking: `document.cookie`, `performance`'s entries, `crypto.getRandomValues`. One that only Chromium has
(`navigator.connection`, `userAgentData`, `deviceMemory`, `performance.memory`) pages ask for first: it comes last. In this order:

1. **The small ones pages use most**, each some lines over what is there: `Node.getRootNode` (45%; with `composed`), `Image` and `Option` (40%), `document.all` (37%: a collection that is `undefined` to `typeof`, `==` and a condition; test262's `IsHTMLDDA`),
   `document.visibilityState` and `hidden` (36%), `document.prerendering` (62%: false), `document.featurePolicy` (32%), `requestIdleCallback` and `cancelIdleCallback` (57%: the deadline, `timeout`), `atob` and `btoa`, `queueMicrotask`, `navigator.appVersion`, `plugins` and `mimeTypes` as headless Chromium lists them,
   `javaEnabled`, `pdfViewerEnabled`, `visualViewport`, `screen.orientation`, the bars (`locationbar`, ...), `event.srcElement` and `returnValue` if item 2 has not, `document.elementFromPoint` and `elementsFromPoint` over the shell's own hit test,
   `Element.checkVisibility`, `webkitMatchesSelector`, `self`, `isSecureContext`, `origin`, `crossOriginIsolated`, `document.fonts` (32%) as far as `ready`, `status`, `size`, `check()`, `load()` and iteration over the page's `@font-face` rules go (`FontFace` itself is
   12bb's).
   A page's clock: until 2026-12-23 `Date.now()` began at 1970. It is being set right on `main` by another commit (`js_wall(vm)` in `src/js/js.h`: the wall clock at the page's start, `vm->epoch`, or `AMB_NOW`'s, and the virtual time since; each
   reading moves it on a little, so that a script that waits on it ends): merge it before item 2, whose cookies live by it, and give `performance.timeOrigin` that `epoch`.
2. **`document.cookie`** (read by 78% of page loads, written by 69%) over the loader's jar, RFC 6265bis as `src/net/` has it for responses: `HttpOnly` unseen and not overwritten, `Secure`, `SameSite`, `Path`, `Domain`, prefixes, expiry, the limits;
   `file:` pages keep none; a frame of another site; `navigator.cookieEnabled` (44%); `cookieStore` (14%) with its promises and `change` event.
3. **`performance`** (66%): `getEntries*` (navigation, resource, paint, mark, measure and visibility entries as far as they are true here: say which are not), `mark`, `measure` (names, options, `detail`; 54%), `clear*`, `timeOrigin`, `toJSON`, `timing` (56%) and
   `navigation`, `PerformanceObserver` (54%; types, `buffered` (53%), `takeRecords`, `supportedEntryTypes` listing only what is really given), `setResourceTimingBufferSize`; `Timing-Allow-Origin`; `memory` last.
4. **`URL` and `URLSearchParams`**: 12bo made them for the pages it draws. Hold them to the standard: the constructor with a base, every getter and setter, `URL.parse()`, `URL.canParse()`, `toJSON()`, `webkitURL` the same object; the live link between a URL and
   its `searchParams` both ways; `URLSearchParams` from a string, a sequence of pairs, a record, an iterable, another one; `append`, `delete(name, value)`, `get`, `getAll`, `has(name, value)`, `set`, `sort` (by code units), `size`, iteration while it
   changes; Chromium's messages (`Failed to construct 'URL': Invalid URL`). The parser, the setters and form decoding pass WPT's 904, 278 and 2,675 cases already (`src/net/url.c`).
5. **`crypto.getRandomValues()`** (49%; types, 65,536 bytes) and `crypto.randomUUID()` from the kernel's randomness, refused when it fails; **`structuredClone()`** (21%), HTML's algorithm, one implementation for `structuredClone`, `history.pushState`'s
   state and `postMessage`: primitives and their wrappers, `Date`, `RegExp`, `ArrayBuffer` (resizable too), views, `Map`, `Set`, errors with `cause` and `stack`, sparse arrays, cycles and shared references, getters called in order, `transfer` of buffers
   (detached after), `DOMException`, `DOMRect` and the geometry kinds, `DataCloneError` with Chromium's words for functions, symbols, nodes, proxies, weak collections. No recursion on the C stack for deep input.
6. **`Blob` (42%), `File`, `FileReader`, `FileList`, `URL.createObjectURL()`**: parts of every kind, `type`, `slice`, `text()`, `arrayBuffer()`, `bytes()`, the reader's events and their order, a blob's URL as an image, a script, a stylesheet, a `fetch`; `FormData` with
   files and the multipart body it makes; a `Response`'s and a `Request`'s `blob()`, `formData()`, `bytes()`, `clone()`, `Response.json()/error()/redirect()`, `Headers.getSetCookie()`; `XMLHttpRequest`'s `responseType` (`arraybuffer`, `blob`, `json`, `document`),
   `upload`, `timeout`, `overrideMimeType`, `on*`; **`navigator.sendBeacon()`** (53%) and `fetch`'s `keepalive` (40%), sent when the page is left too. Streams are another package's (`body` stays away until then).
7. **`CSS.supports()`** (both forms, over the cascade's own parser: it answers what Ambitious really does), `CSS.escape()`, `CSS.registerProperty()`.
8. **The rest of `navigator`, `screen`, `history`, `location`**: `permissions.query()` (21%), `Notification.permission` (20%), `userActivation`, `storage.estimate()`, `connection` (52%), `userAgentData` with `getHighEntropyValues()` (63%), `deviceMemory`, `scheduler`,
   `trustedTypes` (58%): the members that have a true answer in a headless, offline-by-default browser; measure Chromium's. Leave out what would be a pretence (`bluetooth`, `usb`, `serviceWorker`, `getBattery`, `speechSynthesis` (15%), `navigator.keyboard` and `gpu` (10% each), `AudioContext` (9%), ...), so that a page that asks takes its other
   way, and list it in `docs/limitations.md` as left out.

Gates: a page an area with Chromium's console, again with a collection at every chance; a node-comparable part (`URL`, `URLSearchParams`, `structuredClone`, `atob`) also as `tests/js`-like programs if that is simpler to hold; hostile input (a 50 MB string
through `atob`, a clone of a million nodes, a cyclic `detail`, a cookie line of 100 MB, a million marks) under `ulimit -v`; valgrind.
