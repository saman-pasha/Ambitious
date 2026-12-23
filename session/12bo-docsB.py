# the documents of items 2 and 3 (run once from the worktree; COST and IDL filled in below)
import re
def edit(p, reps):
    s = open(p, encoding='utf-8').read()
    for a, b in reps:
        assert s.count(a) == 1, (p, s.count(a), a[:200])
        s = s.replace(a, b)
    open(p, 'w', encoding='utf-8').write(s)
edit('docs/limitations.md', [
('''`<base href>` is not read (every address is resolved against the document's);''',
 '''of a document's base (12bo: `src/net/base.c`): a `style` attribute that stands before the base element, and a style read before a script changed the base, name their images against the base there is at the end, where Chromium's keep the one there was; the images of `<input type=image>`, of `border-image` and of the `background` attribute are not fetched; a frame in another site's frame is sent cookies as its parent's site alone has it, and another site's frame's own parts that site's cookies; `URL` keeps to the standard (`src/net/url.c`: the Web Platform Tests' cases) where Chromium's parser departs from it: @URLDIFF@;'''),
('''; a `select` its `selectedIndex`, its `length` and `add()`, an `a` its `hostname`, `pathname` and `search`)''', '''; a `select` its `selectedIndex`, its `length` and `add()`)'''),
('''of the platform, `URL` and `URLSearchParams` (the URL parser is there, `src/net/url.c`, without its interface), `atob`''', '''of the platform, `atob`'''),
])
edit('docs/security.md', [
('''- **Tested:** `tests/integ/net` (blocked,''', '''- **A document's base URL** (12bo, `src/net/base.c`) says where its addresses lead, never what
  it is: a page's origin, what it may read of this machine, its `Referer` and its
  cookies' site are its own URL's. A page of the network whose `<base href>` names
  a `file:` directory reads none of its files by any of its parts, and a sheet a
  script makes with such a `baseURL` no more (`tests/pages/base-local.html`); a
  `data:` or `javascript:` base is refused. A frame's document is asked for in its
  parent's name: another site's gets no cookie that says `SameSite=Lax` or `Strict`.
- **Tested:** `tests/integ/net` (blocked,'''),
])
s = open('PLAN.md', encoding='utf-8').read()
a = '''  - two faults of the collector found on the way, both in every page before:'''
assert s.count(a) == 1
s = s.replace(a, '''  - a document's base URL (`src/net/base.c`, `src/net/base.h`, `src/script/links.c`): the `href` of the first `base`
    element that has one, a script's too, however it is made, moved, changed or taken away, for all the document
    names: its parts, `srcset`, its links and forms, its style attributes and `<style>`s, `fetch`, `XMLHttpRequest`,
    `import()`, import maps, inline modules, `location`, `history`, `baseURI` and each member that is a URL; what
    stands before the element resolves against the document's own; a style sheet's URLs keep the sheet's; an
    `about:srcdoc` or `about:blank` frame has its parent's as it was when the frame was made; a base a script
    changes while the page is read has the parts after it asked for again. The first `base` with a `target` for each
    link and form without one. A computed value's `url()` is absolute, as Chromium writes it;
  - `URL` and `URLSearchParams`, `webkitURL` (`src/script/url.c`, `src/script/pairs.c`), `Location` and
    `document.location` (`src/script/location.c`), the ten parts of what an `a` or an `area` names, read and set
    (`src/script/links.c`), all over `src/net/url.c` (the parser that passes the Web Platform Tests' cases) and in the
    interfaces' table (`src/script/idl/url.pl`, `pairs.pl`, `location.pl`, `links.pl`): a URL and its `searchParams` one
    list both ways, the iterators live, `sort` by code units, Chromium's words for what each refuses. `Headers` and
    `FormData` are gone through by the same iterators. An immutable prototype (`Location`'s, a `Window`'s,
    `Object.prototype`) refuses another;
''' + a)
a = '''  Gate: `tests/integ/script-cors.sh`, two servers of two origins'''
assert s.count(a) == 1
s = s.replace(a, '''  Gate: `tests/integ/script-base.sh` (`base.html` 25 lines and 20 requests, `base-script.html` 51, `base-modules.html` 8 and
  4, `base-frames.html` 34, `base-moved.html` 19 and 18, each of `base-nav.html`'s 22 clicks; `base-local.html`: an http:
  page whose base is a file:) and `tests/integ/script-url.sh` (`url-api.html` 115 lines, `url-params.html` 97,
  `url-location.html` 90, `url-links.html` 88, each of `url-nav.html`'s 20 assignments, `url-hostile.html`: URLs of 10 MB;
  `url-program.js`, 129 lines as node's), against Chromium's; `tests/integ/script-cors.sh`, two servers of two origins''')
a = '''    that reads pages through Ambitious; CORS is done, above): `<base href>`, `URL` and
    `document.location`, the namespaced methods SVG is drawn with, `innerText` as rendered and the command
'''
assert s.count(a) == 1
s = s.replace(a, '''    that reads pages through Ambitious; CORS, `<base href>`, `URL` and `document.location` are done, above):
    the namespaced methods SVG is drawn with, `innerText` as rendered and the command
''')
open('PLAN.md', 'w', encoding='utf-8').write(s)
p = open('docs/performance.md', encoding='utf-8').read()
a = '\n\n## Hot paths, and what would make them faster'
assert p.count(a) == 1
p = p.replace(a, '''
| a document's base URL, `URL` and the links' parts (Phase 12bo): the base asked of the tree once a change of it, no more than a comparison of the names' count where no `base` element is; callgrind's instructions of `ambitious render` against main's build, the pages of `docs/benchmark.md`; an item of a script's loop by `performance.now()` | @BEFORE@ | @AFTER@ |''' + a)
open('docs/performance.md', 'w', encoding='utf-8').write(p)
