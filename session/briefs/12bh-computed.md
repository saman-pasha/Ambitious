# 12bh: a computed value for every property

Needs 12at's item 1 (the interface table: a computed style's names and accessors are there) on `main`.

**Today** `getComputedStyle(e)` answers nothing for any shorthand (`margin`, `padding`, `border`, `background`, `overflow`, `borderRadius`, `font`, `flex`, `gap`, `transition`, ...) and for 252 of the 480 longhands Chromium enumerates;
its `length` and names are short by as many. Scripts read these all the time: animation libraries, drag and drop, sticky headers, `getComputedStyle(e).cursor`, tests of a page's look. The share of page loads whose CSS uses a property
(chromestatus.com, 2026-12-21): cursor 84%, pointer-events 73%, user-select 67%, touch-action 47%, scrollbar-width 44%, will-change 43%, resize 36%, text-rendering 33%, font-stretch 33%, font-feature-settings 32%, font-variant 31%,
zoom 30%, isolation 28%, text-decoration-line 26%, contain 26%, font-variation-settings 26%, scroll-behavior 24%, scrollbar-color 24%, text-underline-offset 23%, scroll-snap-type 20%, caret-color 19%, scrollbar-gutter 18%.

**Measured**, Chromium 159, the same on every run (`cr-console.js URL` prints a page's console):
- `12bh/shorthands.html`, its console `12bh/shorthands.chromium`, 434 lines: 104 names, each with several values, as computed and as the style attribute writes it back; then positioned, floated-out, inline, grid, vertical and unrendered boxes;
- `12bh/longhands.html`, its console `12bh/longhands.chromium`, a line for each of the 252 longhands: its initial value, whether it inherits, every keyword it takes with what each computes to, and 106 kinds of other values as written back and as computed.
  Make the table of properties from it with a script, not by hand.
- `src/css/` of Chromium: `https://raw.githubusercontent.com/chromium/chromium/main/third_party/blink/renderer/core/css/css_properties.json5` (what a property invalidates tells what it touches) and `computed_style_utils.cc`.

In order of value:

1. **The shorthands.** A shorthand's computed text is made of its longhands' computed (used, where those are used) values: `margin: auto` centred answers `0px 150px`, `10%` answers pixels in a rendered box and `10%` in an inline or an
   unrendered one, `inset` of a positioned box answers used offsets, `grid-template` used tracks. Of note: `background` writes every part of every layer; `flex: 1` answers `1 1 0%`; `outline: none` `3px none rgb(...)`; `border` answers `""` when
   its sides differ, `border-width` `0px` while the style is none; `font` answers `""` when a longhand it cannot say is set; `all` `""`. The serializer of the CSSOM (`src/css/cssom_decl.c`) writes specified shorthands already: share it where the
   two agree, measure where they do not.
2. **The longhands that only have to be told.** 200 of the 252 change nothing that a page at rest shows. They must cost an ordinary page nothing: do not give each a place in every computed style (three more cost the cascade 0.7%). One word a style
   naming an interned set of (property, value) pairs, shared between styles, empty for most, its inherited part handed down, is one way; find the best and measure it. They go through the cascade like any other (`!important`, layers, `inherit`,
   `initial`, `unset`, `revert`, `revert-layer`, `revert-rule`, `all`, `var()`, `attr()`, `@supports`, `@container`), and the reasoner knows them: `css_computed/4`, `css_explain/3` with the rule that won. `CSS.supports()` and `@supports` must go on
   answering what this browser does: a property that is only told, and whose effect a page would see, is not supported until its package lands; say how you decided.
3. **What scripts and the reasoner see of them.** `pointer-events` in `elementFromPoint`, `elementsFromPoint`, `click` and the shell's click (none, inherited, SVG's values: `visiblePainted`, `stroke`, `all`, ...); `interactivity: inert` and the
   `inert` attribute; `user-select` as far as a text's selection asks it; `cursor` as computed.
4. **Stacking contexts and containing blocks** made by `will-change` (of each property that would make one), `isolation: isolate`, `mix-blend-mode` other than normal, `contain` (layout, paint, strict, content), `view-transition-name`, `offset-path`, a
   `position: fixed` within `will-change: transform` or `filter`: the paint order and the containing blocks as Chromium's. The blending itself is 12br's.
5. **`cs.length`, its names and their order**, `cs[i]`, `item()`, iteration, `cs.cssText`, the errors of writing to it.

**Leave** the effects on text and fonts to 12bi, on layout to 12bq (`zoom`, `contain`'s sizes, `content-visibility`, columns, `scrollbar-gutter`), on paint to 12br (blending, `border-image`, `accent-color`, `text-decoration`'s parts): give the value, list
the effect in `docs/limitations.md` as not done.

**Watch for**: `getComputedStyle` of a pseudo-element, of an element in no document, in a frame, in a shadow tree; logical names (`border-block-end-color` of a vertical box); vendor names and their dash (`-webkit-mask-position-x`); a value read
between two changes (nothing stale); a page with 100,000 elements and none of these properties must cascade in the same time and memory as before (callgrind, against `main`).

Gates: the two pages above line for line; each effect of 3 and 4 by a page of its own with Chromium's console, boxes or regions; the cascade's cost on the large page, news, layout and text pages in `docs/performance.md`; the stress collector and
valgrind.
