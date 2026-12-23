# 12bj: anchor positioning, motion paths, timelines of scrolling, view transitions

Needs 12bh (computed values) on `main`; `Element.animate()` and `getAnimations()` are 12ax's. The values and grammars are in `12bh/longhands.chromium`.

**By use** (chromestatus.com, 2026-12-21): view-transition-name 14%, anchor-name 11%, transform-box 10%, animation-timeline 9%, position-anchor 9%, position-visibility 8%, offset-distance 8%, anchor-scope 8%, timeline-scope 8%, position-try-fallbacks 7%,
view-timeline 7%, animation-range 7%, scroll-timeline 4%, position-area 2%.

In order of value; each measured first in Chromium 159 (boxes, and the picture at rest):

1. **Anchor positioning**: `anchor-name`, `anchor-scope`, `position-anchor` (`auto`, popovers' implicit anchor), `anchor()` in insets and `anchor-size()` in sizes and margins with their fallbacks, `position-area` (the grid of nine, spans, `self-` and logical names),
   `anchor-center`, which element an anchor's name finds (tree order, containing blocks, shadow trees), `position-try-fallbacks` with `@position-try`, `flip-*`, `position-try-order`, `position-visibility`; anchored container queries if Chromium 159 has them on.
2. **`offset-path`** (`path()`, `ray()`, basic shapes, `url()`, boxes), `offset-distance`, `-rotate`, `-anchor`, `-position`, their order among `translate`, `rotate`, `scale` and `transform`; **`transform-box`** on HTML and SVG.
3. **Timelines of scrolling**: `scroll()`, `view()`, named ones, `timeline-scope`, `animation-range-*`, `animation-composition`: what an animation shows in a page at rest, scrolled to its top or by `ambitious`'s own scroll. Today `animation-timeline` is passed over
   and each such animation is shown finished, as if the clock ran it: `12bj/timelines.html` (its Chromium console beside it) has eleven boxes, of which Chromium shows seven elsewhere (a `view()` at the page's top at 0.871 of its way, a `scroll()` at its start; only `none`, a name
   nobody gives and an `entry` range already passed are finished, as here). A computed `animation-duration` is `auto` where none is given, not `0s`.
4. **View transitions** at rest: `document.startViewTransition()` (its promises and their order; the callback run; the states it goes through without a frame to draw), `view-transition-name`, `-class`, `@view-transition`, the pseudo-elements in the cascade and in
   `getComputedStyle`.

**Watch for**: cycles (an anchor inside what it positions), an anchor in a scrolled box, a query of layout from a script between two layouts, sticky anchors, writing modes and `direction`, containing blocks made by transforms.

Gates: a page an item with Chromium's boxes and regions, random anchored boxes compared by the thousand; facts that tell the reasoner which anchor a box took and which fallback won (`css_explain`); valgrind; no cost on pages without them.
