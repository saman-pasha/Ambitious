# 12au: the DOM's tree

Needs 12at's item 1 (the interface table) on `main`: read the head of its header, then add your members there. `tests/chromium.idl` has every
interface, member, length and flag. The interfaces you own: `Node`, `Document`, `XMLDocument`, `HTMLDocument` (the tree's
part), `DocumentFragment`, `DocumentType`, `DOMImplementation`, `Element` (the tree's part), `Attr`, `NamedNodeMap`, `CharacterData`, `Text`, `Comment`,
`CDATASection`, `ProcessingInstruction`, `Range`, `StaticRange`, `AbstractRange`, `Selection`, `TreeWalker`, `NodeIterator`, `NodeFilter`, `DOMParser`,
`XMLSerializer`, `XPathEvaluator`, `XPathExpression`, `XPathResult`, `HTMLTemplateElement`'s `content`.

First decide how more than one document lives in a page: a template's contents, `createHTMLDocument()`, `DOMParser`, a detached
fragment. `src/dom` keeps one store whose node 1 is the document, and handles, observers, custom elements, the cascade and
the facts count on it. The likely answer is further document nodes in the same store (an inert document has no view, runs no
script, fetches nothing, upgrades nothing), a node's document found from its root or kept beside it; look at what each module asks
of "the document" before you choose, write the choice into PLAN.md, and measure that a page without any costs nothing.

In order of value:
1. **Creating and moving**: `createElementNS` (SVG and MathML elements made by script are drawn like parsed ones), `createDocumentFragment`,
   `DocumentFragment()`, `Text()`, `Comment()`, a template's `content` (cloned, imported, filled through `innerHTML`; the parser's own
   templates; what a11y, the cascade and the reasoner see of it), `importNode`, `adoptNode`, `cloneNode` of every kind, `insertAdjacentElement`, `insertAdjacentText`,
   `append`, `prepend`, `before`, `after`, `replaceWith`, `replaceChildren` with fragments and strings, `moveBefore`, `outerHTML` set, every refusal
   (`HierarchyRequestError`, `NotFoundError`, `InvalidCharacterError`, `NamespaceError`, ...) in Chromium's words.
2. **Reading**: `compareDocumentPosition`, `getRootNode`, `isEqualNode`, `isSameNode`, `normalize`, `baseURI`, the namespace lookups, `attributes` with `Attr` and a live
   `NamedNodeMap`, `getAttributeNode` and its kin, `hasAttributes`; `CharacterData`'s edits, `splitText`, `wholeText`; `document`'s `implementation`, `doctype`, `location`, `title`
   set, `contentType`, `referrer`, `lastModified`, `dir`, `hidden`, `visibilityState`, `getElementsByName`, `getElementsByTagNameNS`, `elementFromPoint` and `elementsFromPoint`
   (the layout's hit test), `document.all`, named properties, `document.open/write/close` after the load.
3. **Ranges and the selection**: `Range` whole (boundary points kept right through every change of the tree, `cloneContents`, `extractContents`, `surroundContents`,
   `insertNode`, `toString`, `createContextualFragment`, client rectangles from the layout), `StaticRange`, `getSelection()` with its members and
   `selectionchange`. Ranges must cost a page without any nothing at each change.
4. **Walking**: `TreeWalker`, `NodeIterator` (its pre-removal steps), `NodeFilter`; **XPath 1.0** whole (`document.evaluate`, `XPathEvaluator`: htmx uses it at every
   `hx-` lookup).
5. **Parsing and writing**: `DOMParser` for HTML and for XML (a small XML 1.0 parser with namespaces in a file of its own, Chromium's error document for bad
   input), `XMLSerializer` as Chromium writes, `getHTML()`, `setHTMLUnsafe()`, `Document.parseHTMLUnsafe()`, `setHTML()` with the default sanitizer if Chromium 159 has
   it, `innerHTML` in every context.

Gates: a page an area with Chromium's console, again with a collection at every chance; DOMPurify's own test vectors, lit's and Svelte's
templates, htmx and jQuery from npm (in the scratchpad only); a fuzz of random tree operations compared with Chromium by the
serialised result (`tests/exec` has fuzzers to copy); hostile sizes (100,000 deep, a million siblings, 10,000 live ranges).
Speed: the interop and scripted pages' rows of `docs/performance.md` no slower.
