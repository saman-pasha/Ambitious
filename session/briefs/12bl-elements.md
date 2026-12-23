# 12bl: the elements' own members

Needs 12at's item 1 (the interface table) on `main`: read the head of its header, then add your members there. `tests/chromium.idl` has every
interface, member, length and flag; `node tools/bench/idl.js -d` tells what is missing. You own the lines of `HTML*Element` and `Element`'s ARIA and
reflecting members, but for the form controls, `HTMLDialogElement`, popover, `innerText` and scrolling (package 12bm's), a template's `content`
(12au's), a canvas (12ay's) and the `on*` handlers (12at's). In order of value:

1. **Reflecting attributes**, by table: some 600 members only read and write a content attribute. Classes as measured: strings, URLs (resolved
   against the base; the raw text when they do not parse), booleans, longs and unsigned longs with their limits, clamps and defaults
   (`maxLength`, `cols`, `colSpan`, `span`, `size`, `tabIndex`), doubles, enumerated ones with their keywords, missing and invalid defaults
   (`type`, `crossOrigin`, `referrerPolicy`, `loading`, `decoding`, `fetchPriority`, `autocapitalize`, `enterKeyHint`, `inputMode`, `kind`, `scope`, `preload`,
   `method`, `enctype`, ...), nullable strings (all of ARIA's, `role`), element references (`ariaLabelledByElements`, `popoverTargetElement`), token lists
   (`relList`, `sandbox`, `sizes`, `htmlFor`, `part`, with `supports()`), attributes named otherwise (`httpEquiv`, `htmlFor`, `noModule`, `vAlign`, `aLink`).
   Do it by measurement: generate one page that sets every such member of every element to a list of values (and the attribute to
   a list of texts) and prints both sides; Chromium's print is the fixture.
2. **Links**: `a`'s and `area`'s `href`, `origin`, `protocol`, `host`, `hostname`, `port`, `pathname`, `search`, `hash`, `username`, `password`, each set too (over `src/net/url.c`),
   `text`, `toString()`; `base`; `link`, `script` (`text`, `async`, `defer`, `noModule`, `HTMLScriptElement.supports()`), `style`, `meta`, `title.text`.
3. **Images and embedded things**: `img`'s `width`, `height` (as rendered, or natural, or the attribute's), `naturalWidth`, `naturalHeight`, `complete`, `currentSrc`, `x`, `y`,
   `decode()`, `new Image(w, h)`; an image a script makes or whose `src` it sets is loaded, its `load` and `error` events come as tasks, and the
   layout sees it (today the loader fetches a page's parts once, after its parse); `iframe`, `object`, `embed`, `source`, `track`, `picture`,
   `map.areas`; the media elements (`HTMLMediaElement` 39% of page loads, `canPlayType` 23%), their state with nothing to play (`paused`, `readyState`, `canPlayType()` honestly `""`, `play()`'s rejection, `load()`).
4. **Tables**: `caption`, `tHead`, `tFoot`, `tBodies`, `rows`, `createCaption()` and its kin, `insertRow`, `deleteRow`, `insertCell`, `deleteCell`, `rowIndex`, `sectionRowIndex`,
   `cellIndex`, the refusals.
5. **Every HTML element**: `hidden` (with `until-found`), `accessKey`, `contentEditable`, `isContentEditable`, `draggable`, `spellcheck`, `translate`, `dir`, `lang`, `inert`,
   `offset*` and `client*` on every kind of box, `time.dateTime`, `data.value`, `ol.start` and `reversed`, `li.value`, `progress`, `meter` (their clamps), `output`,
   `details.open` with its `toggle` event and its name's group, `slot`, `style`, `dataset` whole, `nonce`, `attributeStyleMap` left out.
6. **Constructors**: `Image`, `Audio`, `Option`; `HTMLElement`'s own for customised built-ins as it is.

Gates: the generated page's console against Chromium's (hundreds of members; no exceptions listed without a reason), a page an area,
again with a collection at every chance; `tests/integ/idl.sh`'s counts. A member that changes how a page looks (`width`, `align`, `noWrap`,
`hidden`, `inert`) is seen by the cascade and the layout as its attribute is.
