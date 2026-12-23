#!/bin/sh
# tests/integ/script-stack.sh -- errors in a page's console, their stacks with them, each page
# read from its file and held to Chromium's line for line (tests/pages/NAME.chromium, written by
# tools/bench/console.js --stacks: each message whole, then each error nothing caught, worded as
# its console words it; the pages' directory cut from every place):
#   stack-places.html: where an error in each kind of a page's code is: inline scripts (their
#     lines and columns the document's, in UTF-16 units), on* attributes (counted from their
#     element's start tag's end), scripts a script inserts or writes, modules, an external
#     script, timers with a text, eval's code and the Function constructor's, a native
#     function's callback, the stack's end;
#   stack-hosts.html: errors in what the browser calls: a custom element's constructor and
#     reactions, listeners of every kind, observers, animation frames, inserted modules, a
#     data: script, a srcdoc frame, a rewritten document; the browser's own errors thrown;
#   stack-console.html: how console.log words an error: its class's name, its message as it is
#     now, its stack as a script left it, errors in arrays and objects;
#   stack-thrown.html: what nothing caught, thrown and rejected: every kind of value;
#   stack-dom.html: a DOMException's: the browser's own have the stack every error has, by the
#     same accessor, one a script made has none;
#   stack-objects.html: a page's own objects in the language's steps: what Headers and FormData
#     give to iterate, for-in over a data set, a list, an element, classes' fields on what the
#     page's constructors made or gave back.
# Then the stacks as the reasoner has them.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-sstack.XXXXXX")
export AMB_WORK=$work
pages="$AMB_ROOT/tests/pages"
amb() { sh "$AMB_ROOT/bin/ambitious" "$@" < /dev/null 2>&1 | sed -e "s|file://$pages/||g" -e "s|$AMB_ROOT|ROOT|g"; }
# a page's console as Chromium's is written: its messages, then its uncaught errors, the lines
# after the first of each kept
console() {
  amb script "$1" > "$work/s.txt"
  awk -v c="$work/c.txt" -v e="$work/e.txt" '
    BEGIN { printf "" > c; printf "" > e }
    /^console [a-z]+ *\[[0-9.]+\] / { sub(/^console [a-z]+ *\[[0-9.]+\] /, ""); f = c; print > f; next }
    /^error +[a-z]+ *\[[0-9.]+\] / { sub(/^error +[a-z]+ *\[[0-9.]+\] /, "error: "); sub(/ \(line [0-9]+\)$/, ""); f = e; print > f; next }
    /^(script|listen|timer) / || /^[0-9]+ scripts, / { f = ""; next }
    f != "" { print > f }' "$work/s.txt"
  cat "$work/e.txt" >> "$work/c.txt"
}
for p in places hosts console thrown dom objects; do
  echo "-- the stack-$p page's console, against Chromium's:"
  console "$pages/stack-$p.html"
  if cmp -s "$pages/stack-$p.chromium" "$work/c.txt"; then echo "the same $(wc -l < "$work/c.txt" | tr -d ' ') lines"
  else diff "$pages/stack-$p.chromium" "$work/c.txt"; fi
done
echo "-- the uncaught errors' stacks, as the reasoner has them:"
amb query "$pages/stack-places.html" "script_error_stack(E, R, S), sub_atom(S, _, _, _, 'Array.forEach')"
rm -rf "$work"
