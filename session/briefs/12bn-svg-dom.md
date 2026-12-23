# 12bn: the SVG DOM and CSS Typed OM

**By use** (share of page loads, chromestatus.com, 2026-12-21): an `<svg>` in 70% of pages, `className` of an SVG element 6%, its animation elements 4.4%, `href` through the DOM 2%; Typed OM's property maps 1.5%. Charts (D3, Chart libraries, Mermaid) call `getBBox`, `getComputedTextLength`, `getTotalLength`, `getPointAtLength`, `getCTM` and `getScreenCTM`: those first.

Needs 12au (`createElementNS`, on `main` through 12bo), 12ay (`DOMMatrix`, `DOMPoint`, `DOMRect`), 12bh (a computed value for every property) for the second half.

**Evidence**, Chromium 159: `$S/briefs/12bn/svgdom.html` with `svgdom.chromium` (108 lines), `typedom.html` with `typedom.chromium` (84 lines), both through `ask.js` (one expression a line; add more and ask again with `cr-console.js`). The interfaces with their members, lengths and flags: `tests/chromium.idl` (`SVG*`, `CSS*Value`, `StylePropertyMap*`). (Path data as objects, `getPathData`, is not in Chromium 159.) What layout and paint know of SVG: `src/paint/svg.c`, `src/layout/` (search it for svg), the pages `tests/pages/svg-*.html`.

In order of value:

1. **Geometry**: `getBBox` (with its options), `getCTM`, `getScreenCTM`, `getTotalLength`, `getPointAtLength` (Skia's own measure of a curve: compare to three decimals), `isPointInFill`, `isPointInStroke`, `checkIntersection` and its kin, the text ones (`getComputedTextLength`, `getSubStringLength`, `getStartPositionOfChar`, `getExtentOfChar`, `getRotationOfChar`, `getCharNumAtPosition`), read from the layout that a read forces; elements in `defs`, not displayed, under `viewBox`, `transform`, nested `svg`s, page zoom.
2. **The live values**: `SVGAnimatedLength`, `SVGLength` (units, conversion against the viewport and the font), `SVGNumber`, `SVGPoint`, `SVGRect`, `SVGMatrix`, `SVGTransform`, `SVGAngle`, `SVGPreserveAspectRatio` and their lists: one object an attribute, written back to it in Chromium's words, its errors; `SVGAnimatedString` for `className` and `href`; enumerations; every element's own interface (`SVGPathElement`, `SVGGradientElement`, the filter primitives) in the table.
3. **CSS Typed OM**: `CSSUnitValue`, the math values and their type algebra, `CSSKeywordValue`, `CSSUnparsedValue`, `CSSTransformValue`, `CSSStyleValue.parse`, the `CSS.px()` functions, `attributeStyleMap`, a rule's `styleMap`, `computedStyleMap()`: which property gives which kind of value.
4. SMIL as scripts see it: `getCurrentTime`, `pauseAnimations`, `beginElement` (what the page shows is at rest).

**Watch for**: a list's object outliving its element, or its attribute changed under it; a hostile path of a million segments asked for its length ten thousand times (measure once, keep it until the attribute changes); `getBBox` in a loop must not lay the page out each time.

Gates: the two pages' consoles; D3 (axes, a pie with labels turned, a force layout's end), Mermaid and one chart library drawing on a page with Chromium's boxes and regions.
