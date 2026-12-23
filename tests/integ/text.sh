#!/bin/sh
# tests/integ/text.sh -- a page's text: innerText and outerText (src/layout/text.c, src/script/texts.c), each page's console
# Chromium's line for line (tests/pages/innertext*.chromium, by tools/bench/text-references.sh):
#   innertext: small pieces of HTML; innertext-page, -boxes: a page's elements at rest; innertext-space: white space, floats
#   and tables; innertext-drawn: SVG, MathML and HTML's elements; innertext-case: text-transform; innertext-set: both set;
#   innertext-hostile, under a memory limit: tables 500 deep, texts of megabytes.
# Then `ambitious text PAGE` over whole pages: exactly the title, the address, an empty line and the body's innerText that
# Chromium has (tests/pages/NAME.text); a page that leads to another (follow.html: a refresh, a script's location.replace;
# follow-saved.html: a file a browser saves, which leaves the page there; follow-click.html: a user's clicks, over two
# pages); a chain of pages without an end; and what it says of a page there is none of.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-text.XXXXXX")
export AMB_WORK=$work
pages="$AMB_ROOT/tests/pages"
amb() { sh "$AMB_ROOT/bin/ambitious" "$@" < /dev/null; }
for p in innertext innertext-page innertext-boxes innertext-space innertext-drawn innertext-case innertext-set innertext-hostile; do
  (ulimit -v 4000000; amb script "$pages/$p.html") > "$work/raw" 2>&1
  { sed -n -e 's/^console [a-z]* *\[[0-9.]*\] //p' "$work/raw"; sed -n -e 's/^error *[a-z]* *\[[0-9.]*\] /error: /p' "$work/raw"; } > "$work/c.txt"
  if cmp -s "$pages/$p.chromium" "$work/c.txt"; then echo "$p: the same $(wc -l < "$work/c.txt" | tr -d ' ') lines"
  else echo "$p: differs"; diff "$pages/$p.chromium" "$work/c.txt"; fi
done
for p in $(cat "$AMB_ROOT/tests/integ/text.list"); do
  amb text "$pages/$p.html" 2>&1 | sed -e "s|file://$AMB_ROOT/|file:///ROOT/|" > "$work/t.txt"
  if cmp -s "$pages/$p.text" "$work/t.txt"; then echo "the text of $p.html: the same $(wc -w < "$work/t.txt" | tr -d ' ') words"
  else echo "the text of $p.html differs"; diff "$pages/$p.text" "$work/t.txt"; fi
done
amb --click '#f' --click '#a' --click '#b' text "$pages/follow-click.html" 2>&1 | sed -e "s|file://$AMB_ROOT/|file:///ROOT/|" > "$work/t.txt"
if cmp -s "$pages/follow-click.used.text" "$work/t.txt"; then echo "follow-click.html, clicked: the same $(wc -w < "$work/t.txt" | tr -d ' ') words"
else echo "follow-click.html, clicked, differs"; diff "$pages/follow-click.used.text" "$work/t.txt"; fi
echo "-- a page that leads to itself, left after twenty times:"
amb text "$pages/follow-round.html" | sed -e "s|file://$AMB_ROOT/|file:///ROOT/|"
echo "-- no page:"
amb text "$pages/no-such-page.html" 2>&1 | sed "s|$AMB_ROOT|ROOT|g"
amb text "$pages/no-such-page.html" > /dev/null 2>&1; echo "exit $?"
rm -rf "$work"
