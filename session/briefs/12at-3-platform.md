# 12at, item 3: the platform's small and basic interfaces

Needs item 1 (the interface table) on `main`: read the head of its header, then add your members there. `tests/chromium.idl`
has every interface, member, length and flag. Put each area into a small C file of its own under `src/script/`. In
order of value:

1. **`URL` and `URLSearchParams`** over `src/net/url.c` (its parser, setters and form decoding already pass WPT's 904, 278 and 2,675 cases):
   the constructor with a base, every attribute's getter and setter, `URL.parse()`, `URL.canParse()`, `toJSON()`, `webkitURL` the same object; the live
   link between a URL and its `searchParams` both ways; `URLSearchParams` from a string, a sequence of pairs, a record, an
   iterable, another one; `append`, `delete(name, value)`, `get`, `getAll`, `has(name, value)`, `set`, `sort` (by code units), `size`, iteration
   while it changes; Chromium's messages (`Failed to construct 'URL': Invalid URL`).
2. **`structuredClone()`**, HTML's algorithm, one implementation for `structuredClone`, `history.pushState`'s state and `postMessage`: primitives and
   their wrappers, `Date`, `RegExp`, `ArrayBuffer` (resizable too), views, `Map`, `Set`, errors with `cause` and `stack`, sparse arrays, cycles and shared
   references, getters called in order, `transfer` of buffers (detached after), `DOMException`, `DOMRect` and the geometry kinds,
   `DataCloneError` with Chromium's words for functions, symbols, nodes, proxies, weak collections. No recursion on the C
   stack for deep input.
3. **`atob`, `btoa`**, `queueMicrotask`, `requestIdleCallback` and `cancelIdleCallback` (deadline, `timeout`), `crypto.getRandomValues()` (types, 65,536 bytes) and
   `crypto.randomUUID()` (the kernel's randomness), `self`, `isSecureContext`, `origin`, `crossOriginIsolated`.
4. **`Blob`, `File`, `FileReader`, `FileList`, `URL.createObjectURL()`**: parts of every kind, `type`, `slice`, `text()`, `arrayBuffer()`, `bytes()`, the reader's events and their
   order, a blob's URL as an image, a script, a stylesheet, a `fetch`; `FormData` with files and the multipart body it makes; a
   `Response`'s and a `Request`'s `blob()`, `formData()`, `bytes()`, `clone()`, `Response.json()/error()/redirect()`, `Headers.getSetCookie()`; `XMLHttpRequest`'s
   `responseType` (`arraybuffer`, `blob`, `json`, `document`), `upload`, `timeout`, `overrideMimeType`, `on*`. Streams are another package's (`body` stays away until then).
5. **`performance`**: `timeOrigin`, `mark`, `measure` (names, options, `detail`), `getEntries*`, `clear*`, `toJSON`, navigation, resource and paint entries as far as
   they are true here, `PerformanceObserver` (types, `buffered`, `takeRecords`, `supportedEntryTypes` listing only what is really given).
6. **`CSS.supports()`** (both forms, over the cascade's own parser: it answers what Ambitious really does), `CSS.escape()`, `CSS.registerProperty()`.
7. **`navigator`, `screen`, `history`, `location`, `visualViewport`, bars**: the members that have a true answer in a headless, offline-by-default
   browser; measure Chromium's; leave out what would be a pretence (`bluetooth`, `usb`, `serviceWorker`, ...), and list it in
   `docs/limitations.md` as left out.

Gates: a page an area with Chromium's console, again with a collection at every chance; a node-comparable part
(`URL`, `URLSearchParams`, `structuredClone`, `atob`) also as `tests/js`-like programs if that is simpler to hold; hostile input (a 50 MB
string through `atob`, a clone of a million nodes, a cyclic `detail`) under `ulimit -v`; valgrind.
