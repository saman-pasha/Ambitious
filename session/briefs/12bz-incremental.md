# 12bz: a script's question for a style or a box costs what changed

**Why.** Scripts ask for styles and boxes between their changes all the time: jQuery's `.css()`, `.show()`, `.hide()`, `.offset()`, `.width()`, sliders,
masonry, poppers, virtual lists, editors, every animation library. Each question after any change runs the cascade of the whole page, the layout of the whole
page, and copies every value and box into the host (`src/script/view.c`: `script_view_update`; the test is `view_rev == dom_revision(d)`). A page of
2,000 elements pays 10 to 20 ms a question, one of 40,000 elements 60 ms and more; Chromium pays for what changed.

**Measured** (2026-12-23, `$S/names/cost/layouts.html`: 100 scripts that each ask for a box in a page the parser is making, 40,000 nodes at the end):
Ambitious 6.0 s of processor time, Chromium 0.6 s. Make more before you build, each with Chromium's time beside it (`performance.now()` around the
loop, `node $S/names/cost/cr.js`): `getComputedStyle(e).display` after `e.className = ...` 1,000 times; `offsetHeight` after `style.height = ...` on one
of 5,000 siblings; the same deep in a tree; a table's cell; a flex item; a float; `data-x` set, then `offsetWidth`; an element made and filled but not yet
in the page, then `getComputedStyle(document.body)`; a class on `<body>`; a rule inserted; a text node's data; 1,000 rows appended, each then measured
(`tests/bench` of tables and virtual lists), jQuery 3's `.slideDown()` and `.show()` on 500 elements, `react-window`, masonry-layout, isotope, slick, swiper
(the survey `$S/libs/`).

**In four steps, each worth having alone** (measure after each; the answers must stay byte for byte what a whole run gives):

1. *Ask for no more than is needed.* A property whose resolved value needs no box (display, colour, opacity, position, z-index, font, transition ...; the list
   is in the head of `view.c`, "RESOLVED VALUES") asks for the cascade alone: the style and the layout get a validity each. Nothing is copied that nobody asked
   for: the style store and the layout tree may be kept in the host as they are until the next run (memory: say what it costs).
2. *See that nothing the page shows has changed.* The DOM's log says what happened since the last run (`d->mutation[]`, one entry a revision; `src/script/named.c`
   and `observe.c` read it so): a node made, a change inside a tree that is not the document's (nor a shadow tree of it), a listener, a slot told, an attribute that no
   selector of any sheet, no presentational hint and no `attr()` names, `value` of a hidden input: none of them moves anything. Only what remains makes the
   style or the layout stale. (Careful: `:has()`, `:empty`, `:nth-child`, sibling combinators, container queries, `counter-increment`, `<style>` text, `<base>`,
   `dir`, `lang`, form state, focus and hover.)
3. *Style what changed.* Keep the cascade's matched rules an element; from the changes collect the elements whose matching or inheritance may differ: the element
   itself and its subtree for a `style` attribute or a class no sibling or descendant selector uses; the siblings after it when one does; everything when in
   doubt (a sheet changed, `:has`, a container). Compute those again, with their parents' values as they are kept, and stop below an element whose computed
   values came out as they were. Values are kept once a run of equal ones (`css_style`'s shared styles), so most elements cost a comparison.
4. *Lay out what changed.* What a block's inside comes to depends on its own styles, its content, the width (and definite height) it is given and the floats and
   margins that reach into it: keep each formatting context's result (its boxes, lines and fragments, in coordinates of its own) with what it was laid out for, and
   take it over when none of its subtree is marked and it is asked for the same; a mark goes up from a changed node to the root. Start with what establishes a
   formatting context of its own (flow-root, flex and grid items, table cells, inline-blocks, absolutely placed boxes) and block children without floats, then
   lines of an unchanged paragraph. Paint and accessibility read the same tree as now: positions come out absolute at the end, or are added up where they are read.

**The rule of proof**: a check mode (`AMB_VIEW_CHECK=1`) that after every partial run makes a whole one beside it and compares every value, box and fragment, printing
the first difference; run over every page of `tests/pages`, the survey's libraries and random pages (a generator: random trees, sheets, changes and questions;
`$S/slots/gen.sh` is one for slots) by the ten thousand. A partial run that is not certain falls back to the whole one, and counts it, so that the counts say
what still falls back and why.

**Not here**: painting only what changed; the first layout's own speed (`docs/performance.md`).
