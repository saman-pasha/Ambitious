# 12bq: zoom, containment, columns: the remaining properties of layout

Needs 12bh (a computed value for every property, the stacking contexts and containing blocks of `contain` and `will-change`) on `main`. The values and grammars are in `12bh/longhands.chromium`. You make them take effect in `src/layout/`.

**By use** (chromestatus.com, 2026-12-21): zoom 30%, contain 26%, text-size-adjust 22%, scrollbar-gutter 18%, scrollbar-width 44% and scrollbar-color 24% (what do they change in headless Chromium, whose bars take no room? measure), content-visibility 12%,
contain-intrinsic-size 11%, field-sizing 9%, column-count 7%, overflow-clip-margin 6%, break-inside 6%, column-width 4%, orphans and widows 3%, column-rule 3%, shape-outside 2%.

In order of value; each measured in Chromium 159 by `getBoundingClientRect` on made and on random pages before it is written:

1. **`zoom`**: every used length of the element and its descendants, fonts, borders (rounded after), images, `em` and `rem`, percentages, `calc()`, viewport units; nested; inherited values taken before or after; `currentCSSZoom`, `getBoundingClientRect`, `offsetWidth`,
   `scrollTop`, `getComputedStyle` of a zoomed element (Chromium 159 follows the CSSWG's 2024 text); SVG, tables, form controls and frames within.
2. **`contain`**: `size` and `inline-size` (what a box with no content measures as, in each formatting context), `layout` (no baseline, a formatting context of its own, ink overflow only), `paint` (the clip), `style` (counters and quotes), `strict`, `content`;
   `contain-intrinsic-*` with `auto`; **`content-visibility: hidden` and `auto`** (what is skipped, its size, `checkVisibility()`, the accessibility tree, `innerText`; `auto` on the screen and off it in a page at rest).
3. **Multi-column layout**: `columns`, `column-count`, `column-width`, `column-gap`, `column-fill`, `column-span: all`, `column-rule-*`, `break-before`, `-after`, `-inside` with their `page-break-*` names, `orphans`, `widows`; balancing as Blink's; blocks, lines,
   images, tables, flex and grid items broken between columns; floats and positioned boxes in them; nested; overflow columns; the rules drawn; `getClientRects` of a broken box; `column-height` and `column-wrap` if Chromium 159 has them on.
4. **`shape-outside`**, `shape-margin`, `shape-image-threshold` (shapes, boxes, images' alpha, gradients) on floats: each line's room beside them.
5. **`field-sizing: content`**, `scrollbar-gutter`, `overflow-clip-margin`, `counter-set`, `interpolate-size` where a page at rest shows it, `reading-flow`'s effect on the accessibility tree, `margin-trim` if 12bk left it.

**Watch for**: percentages of a containing block under size containment; containment and container queries together (12s); absolutely positioned boxes in columns; a column's height with `max-height`; deep nests (each level measures twice: no
exponential time); a table row taller than a column; sizes past LayoutUnit's end.

Gates: a page an item with Chromium's boxes and regions, 4,000 random boxes an item compared and the rows that differ named; the layout of the large page, news and flex pages costs what it did (callgrind, against `main`); valgrind.
