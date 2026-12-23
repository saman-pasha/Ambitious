# 12at, item 2: events, their handlers, exceptions and aborting

Needs item 1 (the interface table) on `main`: read the head of its header, then add your members there. `tests/chromium.idl`
has every interface, member, length and flag; `node tools/bench/idl.js -d` tells what is missing. The lines you own: `EventTarget`,
`Event` and every `*Event`, the `on*` members of `Window`, `Document`, `HTMLElement`, `SVGElement`, `MathMLElement`, `HTMLBodyElement`,
`HTMLFrameSetElement`, `DOMException`, `AbortController`, `AbortSignal`. In order of value:

1. **`EventTarget`** as a constructor and a base class (`new EventTarget()`, `class X extends EventTarget`), listeners on any
   such object, not only on nodes and the window; `addEventListener`'s options (`capture`, `once`, `passive`, `signal`),
   `handleEvent` objects looked up at each call, null callbacks, duplicates, listeners added and removed during a dispatch,
   the order of capture and bubble listeners at the target, exceptions in a listener reported and the rest still called.
2. **`Event`**: `eventPhase`, `srcElement`, `returnValue`, `cancelBubble`, `initEvent`, its constants, `timeStamp`, `composedPath()` through
   shadow trees while and after it is dispatched; `dispatchEvent`'s refusals (`InvalidStateError` for one being dispatched or not
   initialised) and its return value; activation behaviour and its undoing (a cancelled click on a checkbox, a radio);
   `document.createEvent()` with every legacy name Chromium takes and `initUIEvent`, `initMouseEvent`, `initKeyboardEvent`,
   `initCustomEvent`, `initMessageEvent`, ....
3. **The event interfaces' constructors** with their init dictionaries, conversions and defaults as measured: `UIEvent`, `MouseEvent` (every
   coordinate: `pageX`, `offsetX`, `movementX`, `getModifierState`), `WheelEvent`, `PointerEvent`, `KeyboardEvent`, `InputEvent`, `CompositionEvent`, `FocusEvent`,
   `DragEvent`, `ClipboardEvent`, `TouchEvent` as Chromium shows it, `AnimationEvent`, `TransitionEvent`, `ToggleEvent`, `SubmitEvent`, `FormDataEvent`,
   `MessageEvent`, `CloseEvent`, `ErrorEvent`, `PromiseRejectionEvent`, `ProgressEvent`, `PageTransitionEvent`, `PopStateEvent`, `HashChangeEvent`,
   `StorageEvent`, `MediaQueryListEvent`, `SecurityPolicyViolationEvent`, `TrackEvent`, `BeforeUnloadEvent`. Those the browser itself
   fires become instances of theirs.
4. **Event handlers** (`onclick` and every other `on*` name): `'onclick' in el` true, null until set, a function given back as the same one, a
   non-callable object or a primitive as Chromium takes it; `body.onload` and the other names the body forwards to the window;
   a content attribute's text compiled when first needed, with its scope (the element, its form, the document), its function's
   name and `toString()`, a syntax error reported then; the attribute removed or set anew; the handler's place among the
   listeners; `return false`; `onerror`'s five arguments and `return true`; `onbeforeunload`.
5. **Errors reported**: `window.onerror`, `ErrorEvent` (`message`, `filename`, `lineno`, `colno`, `error`), `unhandledrejection` and `rejectionhandled` with their
   `preventDefault()`, `reportError()`; the console's lines unchanged where nothing prevents them. (Another package records
   call positions and stacks, 12bf: if it is on `main`, use it for the columns.)
6. **`DOMException`**: the constructor, `name`, `message`, `code`, the constants, its place under `Error`, its `stack`; every refusal of the bindings and
   the DOM is one (`sh_dom_error` and its like), `[object DOMException]`; `QuotaExceededError` as Chromium 159 has it; uncaught ones in the
   console as Chromium prints them.
7. **`AbortController`, `AbortSignal`** (`abort()`, `timeout()`, `any()`, `reason`, `throwIfAborted()`, `onabort`): in `addEventListener`, in `fetch` (aborted before,
   during and after the response's headers; the body's readers), `Request.signal`; `XMLHttpRequest.abort()` and `timeout` in the
   same spirit.

Gates: a page an area with Chromium's console (`tests/pages/*.html`, `tests/integ/console*.sh`: read how the others are
listed), again with a collection at every chance; the counts of `tools/bench/idl.js -d` before and after. Real code: React 19's and
Vue 3's event handling, zone.js's patches, jQuery 4's `.on/.trigger`, DOMPurify (from npm, in the scratchpad only).
Speed: a dispatch through a 30-deep tree with no listener, with ten; `addEventListener` 100,000 times; none slower than before.
