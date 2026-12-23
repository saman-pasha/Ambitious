# 12bo: apps rendered in the browser, and a page's text

The user wants an agent (the coding endpoint of `saman-pasha/reasoning`) to read web pages through Ambitious, pages that React fills
included. Measured on 2026-12-23 at `6784755`, as words of the visible text against Chromium 159's:

| page | words | why not all |
|---|---|---|
| react.dev, react.dev/learn, nextjs.org/docs, mui.com/material-ui/getting-started (rendered on the server) | 977/983, 1928/1952, 548/548, 387/412 | their hydration stops at `ReferenceError: URL is not defined` |
| `12bo-r18.html` (React 18 from unpkg, every kind of hook) | 45/49 | its `fetch` of another host is refused |
| `12bo-r19.html` (React 19.2 as modules from esm.sh, an import map) | 0/22 | module scripts of another host are refused |
| https://todomvc.com/examples/react/dist/ | 14/105 | `document.location` is undefined, `URL` is not defined |
| https://react-shopping-cart-67954.firebaseapp.com/ | 0/299 | the same, and `a.pathname` is undefined |
| https://docsify.js.org/#/quickstart | 0/651 | `IntersectionObserver` is not defined |

`12bo-poly-todomvc.html` and `12bo-poly-cart.html` are the two apps with stand-ins in script for the first three pieces: TodoMVC then draws
its heading and stops because `'oninput' in document` is false (the `in` operator on host objects is package 12at-1's, see below), the shop
stops at `document.createElementNS is not a function`. The files named here are beside this one. `12bo-cr-text.js URL` prints Chromium's
visible text, `12bo-page-text.sh URL` Ambitious's (set `AMBITIOUS`), `12bo-words.py CHROMIUM OURS` compares them; `12bo-why.html` asks for some forty
members. The network is reachable for measuring through the proxy in the environment; the gates in the repository must not use it.

## The work, in order of value
Land each as its own READY commit.

1. **CORS.** Today every request of another origin is refused as if its server sent no header (`src/script/fetch.c`'s head says so; module scripts
   in `script.c`, near "Access to script at"); `src/net/net.c` reads `access-control-allow-origin` for dictionaries only. Do it as Fetch does and Chromium
   words it: the `Origin` header (`null` for a `file:` page, and after a redirect across origins), modes `cors`, `no-cors`, `same-origin`, credentials modes
   (`omit`, `same-origin`, `include`: cookies and `*` with `Access-Control-Allow-Credentials`), `Access-Control-Expose-Headers` and the safelisted ones, preflights
   (method, headers, their cache with `Max-Age`), redirects; and the guards on a request's headers: in `no-cors` mode only the safelisted ones are sent (today `Content-Type:
   application/json` goes out, where Chromium sends `text/plain;charset=UTF-8`: `12bo-lan.py` shows it; a page can so pass for a program at a
   server of this machine), the forbidden names never. For `fetch()`, `XMLHttpRequest` (`withCredentials`), module scripts and import maps, `<script crossorigin>`,
   `<link crossorigin>`, `@font-face`, and what else asks with CORS. A response's real headers and status text, now that they are read (`Headers` holds all that may be seen).
   Fixtures: `tests/net` has servers; two ports are two origins. Compare whole consoles with Chromium's.
2. **`<base href>`**: not there at all. The document's base URL for all that resolves a URL: the loader's parts, links, forms, images,
   `srcset`, styles in attributes, `fetch`, `import()`, `location` assignment, `baseURI`, `a.href`; the first `base` with an `href` counts, one that a script adds or
   changes too; `target`. A style sheet's own URLs keep the sheet's. An `about:srcdoc` or `about:blank` frame takes its parent's.
3. **`URL` and `URLSearchParams`** (12at-3's item 1: `12at-3-platform.md` has the details, take them all), **`document.location`** (the same object as `window.location`; assigning it
   navigates), **the links' parts** (`a` and `area`: `protocol`, `host`, `hostname`, `port`, `pathname`, `search`, `hash`, `origin`, `username`, `password`, each set too), all
   over `src/net/url.c`.
4. **`createElementNS`, the attributes' `*NS` methods**, `namespaceURI`, `prefix`, `localName`: what a library needs to draw SVG. The store has namespaces already
   (`create_element_ns`, `set_attribute_ns` in `contracts/dom.pl`). The rest of the tree is 12au's.
5. **`innerText` and `outerText`** as HTML computes them from what is rendered (today `innerText` is `textContent`): hidden parts, blocks' and paragraphs' line breaks,
   tables' tabs, white space kept in `pre` with its real tabs, `text-transform`, `select` and its options, `br`; set too. In one C function over the layout and the cascade. And
   **the command `ambitious text PAGE`**: the page's title, its final URL, an empty line, then exactly that text of its `body`; a document that is no page (an image, a PDF)
   is an error with its type and exit 3. Held to Chromium's `document.body.innerText` over fixtures and over the pages above.
6. **A document that is not HTML**: `text/plain`, JSON, a script or a style sheet opened as a page is, in Chromium, a document with one
   `pre` (its `style` attribute too); here its text runs together. An image's document holds an `img`.
7. **The apps again.** Run the table's pages, and besides them client-rendered builds of React, Preact, Vue 3, Svelte 5, Solid and Angular
   (their TodoMVC examples on todomvc.com are such), and see what each stops at next. Do what is small and complete in itself. List the rest
   by app and by missing piece in PLAN.md's 12bo entry: the packages 12at-2 (events, `AbortController`), 12at-3, 12au (the tree), 12ax
   (`IntersectionObserver`, `ResizeObserver`) and 12aw (`MessageChannel`) follow, and will be taken in the order this list gives.
   Keep one React app of your own as a fixture with its libraries' production builds beside it (MIT: keep their licence lines), if it is under 200 KB.

## Beside you
Package 12at-1 is being built at the same time in another worktree: it moves every interface and member into one table (`12at-1-interfaces.md`),
with the lookup order, `in`, descriptors and accessors on prototypes. Do not do any of that, nor touch `js_has`, `js_host_get`'s order or the
prototypes' making beyond adding your members the way the code does now. Put your natives and their helpers in files of their own
(`src/script/url.c`, `src/script/cors.c`, ...), and register each interface's members in one place, so that moving them into the table is
mechanical. Whichever of the two lands second merges the other.

## Gates
A page an area with Chromium's console, again with a collection at every chance; URLs also as programs held to node's answers;
CORS over local servers, HTTP/1.1 and HTTP/2; hostile input (a megabyte of headers, a thousand redirects, a URL of 10 MB, `innerText` of a
table nested 500 deep) under `ulimit -v`; valgrind. What an ordinary page costs, before and after (`docs/performance.md`).
