# 12ay: canvas 2D and the geometry interfaces

Needs 12at's item 1 (the interface table) on `main`: read the head of its header, then add your members there. `tests/chromium.idl` has every
interface, member, length and flag. You own `HTMLCanvasElement`, `CanvasRenderingContext2D`, `OffscreenCanvas`, `OffscreenCanvasRenderingContext2D`,
`ImageBitmap`, `ImageBitmapRenderingContext`, `ImageData`, `Path2D`, `CanvasGradient`, `CanvasPattern`, `TextMetrics`, and the geometry: `DOMMatrix`, `DOMMatrixReadOnly`, `DOMPoint`,
`DOMPointReadOnly`, `DOMRect`, `DOMRectReadOnly`, `DOMQuad`.

The painter has the parts (`src/paint/`): anti-aliased fills and strokes as Skia makes them (`svg.c`'s paths, caps, joins, dashes, gradients,
patterns, filters), images with their mipmaps, shaped text, blending. Use them; put the canvas's own state into new files
(`src/paint/canvas2d.c` for the drawing, `src/script/canvas.c` for the bindings), with a surface of premultiplied pixels for each canvas that is
drawn into, made at its first use. In order of value:

1. **The element**: `width`, `height` (their defaults, a set clearing and resetting all), `getContext('2d', attributes)` (the same object again, null for
   another kind, `webgl` null), the canvas drawn in its page as a replaced element (natural size, ratio, `object-fit`, scaling, `image-rendering`, transforms, opacity), a canvas used as an
   image source, the fallback content's accessibility.
2. **Paths and painting**: `fillRect`, `strokeRect`, `clearRect`, the path methods (`arc`, `arcTo`, `ellipse`, `roundRect`, curves, their refusals: negative radii are
   `IndexSizeError`, NaNs ignored), `fill` and `stroke` with rules and `Path2D`s, `Path2D` from SVG text and `addPath`, `clip`, `isPointInPath`, `isPointInStroke`, caps, joins, miter limits, dashes;
   `save`, `restore`, `reset`, transforms (`setTransform(DOMMatrix)`, `getTransform`, a singular one draws nothing).
3. **Styles**: colours parsed and written back as Chromium writes them (`#rrggbb`, `rgba(…)`, `color(…)`, `currentColor`), linear, radial and conic gradients, patterns with their
   repetition and `setTransform`, `globalAlpha`, every `globalCompositeOperation`, shadows, `filter`.
4. **Images**: `drawImage` in its three forms from images, canvases and bitmaps, smoothing and its quality, `createImageData`, `getImageData` (rounding of
   premultiplied colours as Skia's, out-of-range parts), `putImageData` with a dirty rectangle, `ImageData()`; an origin's taint and its `SecurityError`; `toDataURL`, `toBlob` (PNG here; what Chromium
   gives for the other types, the same picture if not the same bytes).
5. **Text**: `font` parsed and written back, `fillText`, `strokeText`, `maxWidth`, `textAlign`, `textBaseline`, `direction`, `letterSpacing`, `wordSpacing`, `fontKerning`, `measureText` with every metric.
6. **`OffscreenCanvas`**, `transferToImageBitmap`, `createImageBitmap` (crops, `resizeWidth`, `imageOrientation`, `premultiplyAlpha`), `bitmaprenderer`.
7. **The geometry interfaces** whole: constructors, `fromMatrix`, `fromFloat32Array`, a CSS transform's text, `multiply`, `inverse`, 3D, `toString`, `toJSON`; `getBoundingClientRect()` gives a real `DOMRect`.

Gates: pages whose canvases are held to Chromium's region by region (`tools/bench/shot.js`, `tests/integ/paintref.sh`), exact pixels where
nothing is anti-aliased (`getImageData` printed as a hash and as samples); consoles for the state and the refusals, again with a collection
at every chance. Real code: Chart.js, Pixi's canvas renderer or Konva from npm (in the scratchpad only), a page each, looked at
beside Chromium's. Limits: Chromium's largest canvas, memory under `ulimit -v`, a million small `fillRect`s timed against Chromium's.
A page with no canvas costs what it does today.
