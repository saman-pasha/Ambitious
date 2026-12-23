#!/bin/sh
# tests/integ/script-reading.sh -- a script sees the page as far as the parser has read it (src/script/parse.c), and the
# custom elements the parser makes are made as it comes to them (src/script/custom.c). The pages' consoles must be
# Chromium's line for line (tests/pages/NAME.chromium, from tools/bench/console.js):
#   reading.html: the tree each script finds, from one in the head on; the styles and boxes of what is there; elements a
#     script adds, removes, empties and renames while the parser is in them; tables with what is fostered out of them, a
#     select, a form, deferred and module scripts, what comes after </html>;
#   reading-steps.html: the parser's insertions told to a MutationObserver, text by text; the elements of a class made one
#     by one, their reactions and microtasks, in an element that a script emptied or took out; misnested formatting;
#   reading-roots.html: shadow roots the markup declares, there when the parser comes to their template; scripts and
#     handlers in them; a constructor that attached its own, a second root, one on an element that takes none; attachShadow
#     on a declared root, slotchange;
#   reading-elements.html: constructors that fail, return something else, give attributes or children; customized built-in
#     elements; attributes told after the constructor; reactions inside reactions, each element's in a queue of its own.
# Then the facts are of the page as it is at rest, however it came to be.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-sreading.XXXXXX")
export AMB_WORK=$work
amb() { sh "$AMB_ROOT/bin/ambitious" "$@" < /dev/null 2>&1 | sed "s|$AMB_ROOT|ROOT|g"; }
pages="$AMB_ROOT/tests/pages"
# a page's console as Chromium's is written: its messages, then its uncaught errors
console() { amb script "$1" > "$work/s.txt"; sed -n -e 's/^console [a-z]* *\[[0-9]*\] //p' "$work/s.txt"; sed -n -e 's/^error *[a-z]* *\[[0-9]*\] /error: /p' "$work/s.txt"; }
for p in reading reading-steps reading-roots reading-elements; do
  echo "-- the $p page's console, against Chromium's:"
  console "$pages/$p.html" > "$work/c.txt"
  if cmp -s "$pages/$p.chromium" "$work/c.txt"; then echo "the same $(wc -l < "$work/c.txt" | tr -d ' ') lines"
  else diff "$pages/$p.chromium" "$work/c.txt"; fi
done
echo "-- the page's facts at rest: what came into the element a script emptied, the one a script took out, the list it renamed:"
amb query "$pages/reading.html" "dom_attr(E, id, emptied), dom_children(E, Cs), member(C, Cs), dom_attr(C, id, I)"
amb query "$pages/reading.html" "dom_attr(E, id, gone)"
amb query "$pages/reading.html" "dom_attr(E, id, renamed), dom_children(E, Cs), length(Cs, N)"
rm -rf "$work"
