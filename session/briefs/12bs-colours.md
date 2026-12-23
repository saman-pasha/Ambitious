# 12bs: the colours and images of today (CSS Color 4 and 5, CSS Images 4)

Independent of every other package; 12bt (media queries, units, math) runs beside you in the same files: take `main` often. Measured on 2026-12-23: **no colour function newer than `hwb()` is read here, and no list of limitations says so.** `color-mix()` is on 26% of page loads, relative colours on 13%,
`oklch()` is the whole palette of Tailwind 4 and of the kits built on it: such pages come out black on white, or with the colour of a rule before.

Your evidence is in `/tmp/claude-0/s/892025117140/scratchpad/briefs/12bs/` (`*.chromium`: Chromium 159's answers; run a page here with `sh bin/ambitious script FILE`, in Chromium with `NODE_PATH=$(npm root -g) node ../cr-console.js file://FILE`): `colors.html`, and `values.html`: 335 properties, each with 721
kinds of values (66 of colours, 38 of images) and every keyword (`python3 -I compare.py DIR` compares two sweeps, `comp.txt` has the pairs that compute otherwise by kind; the page takes some minutes here: split it with `mkvalues.py FROM TO OUT`).

**Each item is a step of its own**: finish it with its gates, commit it as `READY: ...`, then go on. In this order:

1. **The colours**: `lab()`, `lch()`, `oklab()`, `oklch()`, `color()` in every space (`srgb`, `srgb-linear`, `display-p3`, `display-p3-linear`, `a98-rgb`, `prophoto-rgb`, `rec2020`, `xyz`, `xyz-d50`, `xyz-d65`), percentages and numbers, `none`, hues in every unit, `calc()` in a channel, alpha; modern `rgb()`,
   `hsl()` and `hwb()` with `none`; `-webkit-link`, `-webkit-activelink`, `-webkit-focus-ring-color`. Computed and written text as Blink's, to its digits; drawn as Skia draws them (what is outside sRGB is cut, not mapped; floats to bytes with Skia's rounding, blended with alpha as it does): measure pixels
   for each space, in and out of gamut. One reader for the cascade, the painter, SVG's `fill`, `stroke`, `stop-color`, `flood-color`, `lighting-color`, `@property`, `<input type=color>` and, later, canvas.
2. **`color-mix()`** (every space, percentages that do not come to 100, hue methods, `none`, alpha premultiplied, more than two colours, no space: oklab), **relative colours** (`rgb(from var(--c) r g b / 50%)`: every function, `calc()` over the channel keywords, `alpha`), `contrast-color()`, `alpha()`,
   `light-dark()` within them; `currentcolor` within them (when it is resolved, what a child inherits); `var()` in any place; transitions' and animations' mixing of such colours at rest.
3. **Gradients** (today `90deg in oklch` is drawn in sRGB from top to bottom, the angle lost with the space, and a stop whose colour is not read is left out): `in oklch longer hue` and the other spaces (Skia's own interpolation; `srgb` with legacy colours stays as it is), colour hints, `conic-gradient()` and `repeating-conic-gradient()`, the prefixed forms (`-webkit-linear-gradient(top, ...)`, `-webkit-radial-gradient`, `-webkit-gradient(linear, ...)` and
   `(radial, ...)`: still in a great many sheets as the first of two declarations, sometimes as the last), in `background-image`, `mask-image`, `list-style-image`, `content`, `border-image-source`.
4. **`image-set()`** (resolution against the scale, `type()`, gradients in it) and `-webkit-image-set()`, `cross-fade()` and `-webkit-cross-fade()`, `image()`; what is fetched and what is not.
5. **Computed texts**: gradients, shadows and filters keep their colours as written here (`linear-gradient(red, blue)`, `red 1px 1px`); Chromium writes `rgb(255, 0, 0)`, all four lengths, resolved URLs. Animation and transition names are written as a system colour when they share its name (`Canvas`).

**Watch for**: a colour is a `uint32_t` in the cascade, the display list and the facts: keep the common case as cheap as it is (a wide colour beside it, only where one is used); the facts' text of a colour (`paint_*`, `css_computed`) and the reasoner's rules on contrast; forced and dark schemes; opacity and
blending; hostile values (`NaN`, `infinity`, a mix within a mix a thousand deep, 100,000 stops).

Gates: a page an item with its values and its regions, exact where Chromium's pixels are (`tests/integ/shot.js`); a page with Tailwind 4's whole palette, in light and dark, every swatch the same byte; the paint and cascade of the large, news and SVG pages cost what they did (callgrind, against `main`); valgrind.
Bring `docs/limitations.md` up to date.
