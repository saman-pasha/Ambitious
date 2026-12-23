# 12bb: fonts from scripts (CSS Font Loading) and a font face's own descriptors

**By use** (share of page loads, chromestatus.com, 2026-12-21): `@font-face` 71%, **`document.fonts` 32%**, `<link rel=preload as=font>` 14%, **the `FontFace` constructor 11%**. Here `document.fonts` is undefined, so a page's
`document.fonts.ready.then(...)` throws and its script ends there; that is why this package comes early.

Needs the interface table (12at item 1, on `main`: `src/script/idl.h`'s head) and events (12at-2: `EventTarget` as a base, `FontFaceSetLoadEvent`). The style sheets' rule objects are `src/css/cssom*.c`; faces are fetched by `src/net/` and read by `src/paint/font*.c`;
the painter's order of choice is there already (weight, style, `unicode-range`: look before you write).

**Evidence**, all from Chromium 159: `$S/briefs/12bb/fontset.html` with `fontset.chromium` (93 lines: the set, each member, every error's words, the events and their order, `load()`, `check()`, faces from bytes, rules added, removed and renamed) and `observers.html` with `observers.chromium` (what pages and the libraries
FontFaceObserver and WebFont do). Serve the directory over HTTP (`python3 -m http.server --bind 127.0.0.1 --directory $S/briefs/12bb PORT`); the pages' `fonts/` are three of `tests/pages/fonts/`. Chromium's own `OTS parsing error` and `Failed to load resource` lines are the browser's, not the page's: leave them out of the comparison.

In order of value:

1. **`document.fonts`**, the page's `FontFaceSet`: the style sheets' faces in cascade order, then the ones scripts added; `size`, iteration, `forEach`, `has`, `add`, `delete`, `clear` (a sheet's face is not deleted, no error), `status`, **`ready`** (a promise that resolves with the set once no face is loading **and the layout
   that needs them is done**, made anew when loading begins again), `check()` and `load()` (the font shorthand parsed by the CSS code that is there; the text's characters against `unicode-range`; which faces a weight and a style choose), `loading`, `loadingdone`, `loadingerror` with `FontFaceSetLoadEvent`. `ready` against `load`: `observers.chromium` has the order.
2. **`FontFace`**: made from `url()`, `local()`, an `ArrayBuffer` or a view; its eleven descriptors read and written (parsed as the at-rule's are, written as Chromium writes them; the ones that fail throw or leave the face in `error`, as the evidence shows), `status`, `load()`, `loaded`; **an added face takes part in the choice of a font at once**, layout done again when it is loaded, removed or cleared.
   A sheet's face and its rule are one: what is written to one is read from the other.
3. **The at-rule's descriptors that draw**: `ascent-override`, `descent-override`, `line-gap-override`, `size-adjust` (Next.js writes these four for every page with `next/font`), `local()` by full and PostScript name, a source passed over for the next one when its bytes are no font, `tech()` in `src`, `font-display` (at rest: what is drawn once the page's loads are done; `optional`'s case).
   Compare boxes and pictures.
4. **`preload`** of a font used once, not fetched twice; a cross-origin face without CORS is refused (12bo built the check: `src/net/cors.c`); `data:` and `blob:` sources (12at-3 brings `blob:`).

**Watch for**: a face held only by a promise or by the set (the collector); a frame has a set of its own; the snapshot's facts of a fetched face, one loaded by a script among them; what the shape cache is keyed by when a face comes or goes; fonts whose bytes are hostile (12v's fuzz corpus through `new FontFace(name, bytes)`); a page that adds a thousand faces.

Gates: the two pages as fixtures with Chromium's consoles; a page of overrides with Chromium's boxes; the two libraries (FontFaceObserver, WebFont Loader; from npm, as `$S/corpus` has the others) each doing its work on a page.
