# 12bx: what a script writes goes through the page's own parser

**Why.** `document.write` puts text into the page parser's input. Today (`src/script/script.c`: `sh_write_here`) every write of a script is
joined with that script's earlier ones and the whole is parsed anew as a fragment; the nodes the earlier parse made are taken out and new
ones put in. So: elements a script took hold of between two writes are thrown away; markup left open does not hold what follows
(`document.write('<div id=ad>')` in one script, `</div>` in the next); a comment left open does not hide what follows; a written external
script does not stop the parser, so an inline script written after it runs before it (`document.write('<script src=lib.js></script><script>
use(lib)</script>')` fails); an opened document (`d.open(); d.write(a); d.write(b); d.close()`, what widgets do with their iframes) is parsed
again from its start at every write.

**Measured**: `names/p4.html` and `p4.chromium` in the scratchpad (Chromium 159; run with `NODE_PATH=$(npm root -g) node
$S/briefs/cr-console.js URL`), `names/p3.html` + `p3.chromium` (writes of a script in the head, a cell, after the script took itself out).
Measure more before you build: writes from a timer after load (they open the document), `write` in a deferred or async script (ignored, a
console line), `open` with one and two arguments, `writeln`, `close` without `open`, writes into a frame's document from its parent,
`document.write` of `<html>`, `<body class=x>`, `<head>` parts, tables' parts, half a tag (`write('<p cla'); write('ss=x>')`), half a
character reference (`write('&am'); write('p;')`), a write inside a written script inside a written script, `currentScript` in each.

**How** (a design to check, not an order):

1. *The tokenizer and the tree builder can stop and go on.* `src/html/tokenizer.c`'s `html_tokenize_run` already goes on from an `html_tz`, and
   `src/html/tree.c`'s `build_driven` drives it. Add: a stop after a script's end tag (the tree builder tells which element); "more input may
   come": at the end of the input so far, everything up to the last whole token is emitted, the place goes back to the start of the token
   that is not whole (a tag, a comment, a character reference, a raw text's possible end tag), and no EOF token is made.
2. *The parser's state at each script's end tag.* `src/script/parse.c` lets a script see the page as far as it is parsed, by taking the
   later steps of the whole page's parse back and making them again. For a write the parser has to go on from there: keep, at each script the
   parser stops at, a copy of the builder's state (`html_tb`: the stack of open elements, the list of active formatting elements, the modes,
   the head and form pointers) and the tokenizer's place, beside the page's `html_parser` (its tokens are read again when formatting
   elements are made anew).
3. *A written text's parser* is a copy of that state with an input of its own, working on the page's document itself. A write appends (or, from a
   script it runs, inserts at the insertion point); the parser goes on; at a written script's end tag it is run at once when it is inline
   and nothing blocks, else the parser waits for it (HTML 13.2.6.4.8, "text"; 8.4.3; 4.12.1.1, "prepare the script element").
4. *After the script*, its external scripts run, each with the rest of the input still unread. When the input is used up and the state is the
   one at the script's end tag (the same open elements, the same formatting elements, the same mode, no half token), the page goes on with
   the steps kept. If not, the rest of the page's own text goes through this parser too: an element of a token that the first parse made an
   element of is that same element (its place in the source is its name: so the loader's resources stay with their elements), put where this
   parser puts it; what the first parse made and this one does not is dropped, and what is new is fetched as a script's own insertion is.
5. *A document opened* (`document.open`, or a write after load) has such a parser from the empty state, fed by each write; `close` ends its input.
6. Custom elements written are made as the parser makes them (`script_custom_parsed`), MutationObservers get one record a node.

**Done when** `p3`, `p4` and the pages you measured answer as Chromium (into `tests/pages/` with a gate of their own), `tests/integ`'s write
fixtures are unchanged or shown to have been wrong by Chromium, a 1 MB document written in 10,000 pieces takes about the time of one written
whole (it is quadratic today: say the numbers), the page parse costs no more than before for a page that writes nothing (measure
`tools/bench`'s pages), and the documents say it (`docs/limitations.md`, `PLAN.md`, `src/html/tree.c`'s and `script.c`'s heads).
