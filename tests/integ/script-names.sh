#!/bin/sh
# tests/integ/script-names.sh -- elements found by their id and their name (src/script/named.c), and the console
# (src/js/console.c). The pages' consoles must be Chromium's line for line (tests/pages/NAME.chromium, from
# tools/bench/console.js):
#   names-window.html, names-window-object.html: elements as names of the window and the object that has them, between
#     Window.prototype and EventTarget.prototype: what hides them, what refuses to be written, deleted, defined;
#   names-document.html, names-document-own.html: the document's own properties that forms, images, embeds, frames and
#     objects make, as elements come, go and are named anew;
#   names-parsed.html: both while the parser is still reading the page; names-lists.html: what a collection refuses;
#   console.html, console-format.html: the console's members, counts, timers, contexts, tasks, format strings;
#   console-errors.html, console-errors-kinds.html (with their stacks), console-order.html: errors written and errors
#     nothing caught, which of their getters run, and in what order.
# (A timer's milliseconds are left out on both sides.)
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-snames.XXXXXX")
export AMB_WORK=$work
pages="$AMB_ROOT/tests/pages"
# a page's console as Chromium's is written: its messages, then its uncaught errors, each with the lines that go on with it
console() {
  sh "$AMB_ROOT/bin/ambitious" script "$1" < /dev/null 2>&1 | awk '
    /^console [a-z]+ *\[[0-9]*\] /  { sub(/^console [a-z]+ *\[[0-9]*\] /, ""); log_[++n] = $0; on = 1; next }
    /^error +[a-z]+ *\[[0-9]*\] /   { sub(/^error +[a-z]+ *\[[0-9]*\] /, ""); err[++m] = "error: " $0; on = 2; next }
    /^(script|listen|timer|write|define|observe|storage) / || /^[0-9]+ scripts, / { on = 0; next }
    on == 1 { log_[++n] = $0 }
    on == 2 { err[++m] = $0 }
    END { for (i = 1; i <= n; i++) print log_[i]; for (i = 1; i <= m; i++) print err[i] }' |
    sed -E -e "s|file://$pages/||g" -e 's/^([^ ]+: )[0-9.e-]+ ms/\1N ms/'
}
for p in names-window names-window-object names-document names-document-own names-parsed names-lists \
         console console-format console-order console-errors console-errors-kinds; do
  echo "-- the $p page's console, against Chromium's:"
  console "$pages/$p.html" > "$work/c.txt"
  if cmp -s "$pages/$p.chromium" "$work/c.txt"; then echo "the same $(wc -l < "$work/c.txt" | tr -d ' ') lines"
  else diff "$pages/$p.chromium" "$work/c.txt"; fi
done
rm -rf "$work"
