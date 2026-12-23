# 12br: the remaining properties of paint

Needs 12bh (a computed value for every property, the stacking contexts of `mix-blend-mode` and `isolation`) on `main`. The values and grammars are in `12bh/longhands.chromium`. You make them take effect in `src/paint/`.

**By use** (chromestatus.com, 2026-12-21): resize 36%, isolation 28%, scrollbar-color 24%, background-position-x and -y 19% and 9%, mix-blend-mode 12%, background-attachment 10%, border-image 7%, accent-color 6%, list-style-image 6%, background-blend-mode 4%,
print-color-adjust 4%, corner-shape 2%, shape-rendering 2%.

In order of value, each measured first by pictures at 1 and 2 device pixels (`tests/integ/shot.js`) and by `getComputedStyle`:

1. **Blending**: `mix-blend-mode`'s sixteen modes and `plus-lighter` on boxes, text, images, inline SVG and SVG elements, within groups isolated by `isolation`, opacity, filters, masks, transforms and 3D; the root's own backdrop; **`background-blend-mode`** by
   layer, with the colour below; Skia's arithmetic (8 bits, premultiplied, its rounding).
2. **`border-image`** (source, slice with `fill`, width, outset, repeat: `round` and `space` as Blink rounds them), gradients and SVG as sources, with `border-radius`, on tables with collapsed borders, inline boxes cut by lines; `-webkit-border-image` and
   `-webkit-mask-box-image` with the same code.
3. **`background-attachment: fixed` and `local`** (under a transform, in a scrolled box, on the root, with `background-clip: text`); `background-position-x` and `-y` as longhands (relative to edges, in lists).
4. **`accent-color`** on every control that takes it, in both schemes, with Blink's choice of the mark's colour by contrast; **`list-style-image`** (its size, its baseline, gradients, `image-set()`, a broken one); the grip of **`resize`**; `caret-color` on a
   focused field if the shell shows a caret; drawn scrollbars only if headless Chromium's picture has them (`scrollbar-color`, `::-webkit-scrollbar`: measure).
5. **`corner-shape`** (`superellipse()`, its names) on borders, backgrounds, clips, shadows and outlines; `border-shape`; `-webkit-box-reflect`; `image-orientation: none` (EXIF); `object-view-box`; `shape-rendering`, `color-rendering`.

**Watch for**: blending with the page's own background (the canvas) when nothing isolates it; groups' bounds and their memory (a page of 20,000 px with a blend on each element); the display list's order; the facts the reasoner has of paint
(`paint_*`): a blended box says so.

Gates: a page an item with its regions, exact where arithmetic is exact; the paint of the large page, news and SVG pages costs what it did (callgrind, against `main`); valgrind.
