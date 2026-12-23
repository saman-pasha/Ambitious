# 12by: frames as they come

**Why.** `postMessage` is on 54% of page loads, `srcdoc` on 11%, sandboxed frames on 25%, `window.frames` on 10% (chromestatus.com,
2026-12-21): advertising, analytics, consent banners, captchas, embedded players and payment forms put an `iframe` in by script and talk to
it at once. Today (`src/shell/frame.c`, `src/script/frames.c`; `docs/limitations.md`, the Frames row) a frame is made once, for each iframe
there is after the scripts of the page's parse have run: a script right after `<iframe>` finds `contentWindow` null and `window.length` 0
(what follows then throws: `f.contentWindow.document`, `f.contentDocument.write`), an iframe a script inserts is never made, a `src` or
`srcdoc` a script changes is not loaded, a frame's `location` set does nothing, a frame taken out goes on running. At most 32 frames a page.

**Measured** in Chromium 159 over HTTP (a `file:` page's frames are of opaque origins, so serve the pages:
`python3 -m http.server PORT --bind 127.0.0.1` in the directory; `NODE_PATH=$(npm root -g) node $S/briefs/cr-console.js URL 6000`; ours:
`env -u HTTPS_PROXY -u HTTP_PROXY sh bin/ambitious script URL`): `$S/fr12by/g1.html` (the parser's frames), `g2.html` (frames scripts put in),
`g3.html` (when load comes), `sub.html`, each with its `.http.chromium` (and `.chromium`, over `file:`). What they say:

- *An iframe has its window at its insertion*, by the parser or a script (append, a fragment of two, `innerHTML` of a connected parent, a
  subtree brought in; also in a `display:none` box; not outside the page, not in a template): `window.length` counts it at once,
  `contentWindow === window[i]`, its document an initial `about:blank` one: `readyState` "complete", `compatMode` "BackCompat",
  `<html><head></head><body></body></html>`, its origin and `referrer` the page's, `baseURI` the page's.
- *Without a src, with an empty one, `about:blank` or `about:blank#x`* that document is the frame's: its `load` fires at the iframe **before
  `appendChild` returns** (from the parser: before the script after it runs; two iframes of one fragment: after both are in, in order), and what a script put
  into the document, or on the window, stays. `about:blank#hash` as a src fires its load a little later (`z-load` never came before the page's: see g1).
  A src that is no URL is `about:blank` with a later load. `iframe.remove()` in its own load handler works.
- *With a src or srcdoc* the initial document is there first; the real one comes as a task: the same window object (`contentWindow === c0`), another
  document; `srcdoc`'s keeps what a script had put on the window (`c0.kept` 1). `contentDocument` of another origin is null at once. Its scripts run, then its
  window's load, then the iframe's `load` event; a message its script sends comes before that load when it was sent from the parse.
- *`javascript:` as src*: run as a task in the frame; a string result is its document (quirks), `load` fires; `void 0` leaves the initial one, with
  its load.
- *Its realm*: `w.Array !== Array`, `w.eval` runs there, a script element put into its document runs there, `w.setTimeout`, `w.addEventListener`,
  `new w.Event`, `w.document.createElement('p') instanceof w.HTMLElement`; boxes in it are measured (`getBoundingClientRect` 284 wide: the frame's
  300 less its body's margins).
- *Moved in the tree* (append again): the old window is closed, another one made, another load; *taken out*: `contentWindow` and `contentDocument` null, the old
  window's `closed` true, `length` 0, `parent` null, `frameElement` null, its document stays readable; `window.length` counts down; its timers no longer run.
- *`src` set*: another document, loaded, load fired; the same src set again loads again; only a hash changed: no load; `src` removed: `about:blank`, a
  load; `srcdoc` set wins over src; removed: back to src or `about:blank`, a load.
- *`doc.open()/write/close()`* on the initial document: the written scripts run during `write`, `readyState` "loading" till `close()`, whose return
  comes after the iframe's `load`; `doc.URL` becomes the writer's page's (12bx has the parser that writes go through).
- *Names*: `iframe.name` before insertion names its window (`window.nn`, `frames.nn`); the attribute changed later changes `w.name`? No: see g2's lines
  "the attribute changed" and "its window named" (the window's own name is what the page's names go by).
- *Navigation from outside or inside*: `w.location.href = u`, `w.location.replace(u)`, `src`: loaded as a task, then the iframe's load.
- *The page's own load* waits for its frames' (also those scripts put in before it), `DOMContentLoaded` does not (g3). A lazy frame far below is not loaded and
  holds nothing.

**How** (a design to check, not an order):

1. *A frame made at the insertion.* One function that takes ONE iframe element come into the document (the parser's steps: `script_arrive` in
   `src/script/parse.c`; a script's: where the DOM's log is read at the end of each member's call, as `script_named_sync` and
   `script_slots_check` do) and gives it a window: a VM and its stores for an `about:blank` document. A VM costs about what `ambitious js` starts
   with: measure it (a page with 100 iframes; a realm's interfaces are made lazily already), and give the frames' table a size that grows
   (Chromium: 1,000 a page).
2. *Its load as a task*: the document fetched through the page's loader when the loader is idle (the shell's `fr_load` cut into: make the
   document, run its parse's scripts, its load), its steps in the one event loop of `script_frames_run`, so that several frames load as they come.
   What a session keeps (`load_page` in `src/shell/main.c`) and what the snapshot's facts say (`net_frame/6`) go by the frames there are at rest.
3. *Changes*: `src`, `srcdoc`, `sandbox`, `name` attributes changed, the iframe moved or taken out (its window closed: its timers, tasks and
   observers dropped; objects others hold of it stay readable), a frame's `location`, `history` inside a frame, a link or form whose target is the
   frame (`target=name`: today not followed; at least a hidden iframe as a form's target).
4. *Layout*: a frame inserted after the first layout has the box and viewport of its iframe whenever its scripts ask (`script_view_update` runs a
   frame's own layout); painting takes the frames there are at the end.

**Limits to keep**: the depth and self-reference rules of `fr_load`, sandbox flags, the console's words; a page that inserts frames without end stops at
Chromium's 1,000; memory under `AMB_GC_STRESS=1` and valgrind without leaks when frames come and go 10,000 times.

**Measures**: g1 to g3 the same as Chromium's; pages of your own over HTTP from two origins (127.0.0.1 and localhost); the gates `frames`, `script-frames` and
their kin; libraries that need it: Google's `gtag` stub, `iframe-resizer`, `penpal`, Stripe's and reCAPTCHA's loaders (what they do before the network
answers), `core-js`; the row of `docs/limitations.md` rewritten; `docs/performance.md`: a page with 100 `about:blank` frames.

**Not here**: `window.open` (one window a session), workers (12aw), `MessageChannel` between frames (12aw), printing.
