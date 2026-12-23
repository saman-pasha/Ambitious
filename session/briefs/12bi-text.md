# 12bi: text and fonts, the remaining properties

Needs 12bh (a computed value for every property) on `main`; the values, their inheritance and their grammar are in `12bh/longhands.chromium` and are 12bh's. You make them take effect in shaping, line breaking and drawing.

**By use** (share of page loads whose CSS has the property, chromestatus.com, 2026-12-21): text-rendering 33%, font-stretch 33%, font-feature-settings 32%, font-variant 31%, text-wrap 26%, text-decoration-line 26%, font-variation-settings 26%,
text-underline-offset 23%, text-decoration-color 19%, -thickness 16%, -style 16%, -skip-ink 13%, font-variant-numeric 13%, text-underline-position 10%, font-optical-sizing 9%, font-variant-ligatures 9%, font-kerning 5%, font-size-adjust 5%,
font-synthesis 4%, text-box 4%, hyphenate-character 2%, text-autospace 2%, text-justify 2%.

Measure each in Chromium 159 first (boxes by `getBoundingClientRect`, line breaks by `getClientRects`, pictures by `tests/integ/shot.js`), with the machine's own fonts and with web fonts of the tests that have the tables (`tests/pages/`'s fonts, or
one made for the page with a script: small, free, its licence kept beside it). In order of value:

1. **Decorations**: `text-decoration-line`, `-style` (double, dotted, dashed, wavy: Skia's and Blink's own geometry), `-color`, `-thickness` (`from-font`, percentages, `calc()`), `text-underline-offset`, `text-underline-position` (`under`, `from-font`, `left` and
   `right` in vertical text), `text-decoration-skip-ink` (the gaps are cut out of the glyphs' outlines), `text-decoration-inset`; each decorating box's own values on its descendants, across inline boxes, baselines and font sizes; `text-shadow` of them.
2. **OpenType features** through `src/paint/shape.c`: `font-feature-settings`, `font-variant-ligatures`, `-numeric`, `-caps` (synthesized small and petite capitals where the font has none: the size Blink takes), `-east-asian`, `-position`, `-alternates` with
   `@font-feature-values`, `font-kerning`, `text-rendering` (what `optimizeSpeed` and `geometricPrecision` change), `letter-spacing` turning ligatures off, a `@font-face`'s own `font-feature-settings`; the order in which they win.
3. **Choosing a face**: `font-stretch` in the choice and in `@font-face`'s ranges, `font-synthesis-*`, `font-size-adjust` (each metric, `from-font`), `font-language-override`, `unicode-range`; the machine's condensed faces.
4. **Variable fonts**: `font-variation-settings`, `font-weight`, `font-stretch`, `font-style` and `font-optical-sizing` as axes (`fvar`, `avar`, `gvar`, `HVAR`, `MVAR`, `CFF2`), outlines, advances and metrics to the unit; fonts of hostile bytes.
5. **`text-wrap: balance` and `pretty`** (Blink's own search and its limits: how many lines, what stops it), `text-wrap-style: stable`, `white-space-collapse` and `text-wrap-mode` as longhands of `white-space`, `text-box-trim` and `-edge`, `text-autospace`,
   `text-spacing-trim`, `hyphenate-character`, `hyphenate-limit-chars`, `text-justify`, `initial-letter`, `ruby-align`, `ruby-position` and `ruby-overhang`, `text-emphasis-position`.

**Watch for**: the shape cache's key (a feature or an axis more must not mix two texts, nor make the common case slower); a decoration's place in the paint order; bidi and vertical text; what the accessibility tree says of small capitals; a text's facts.

Gates: a page an item with Chromium's boxes and regions; the shaping of a long article costs what it did (callgrind, against `main`); every font of the fuzz corpus with random features and axes, clean under valgrind.
