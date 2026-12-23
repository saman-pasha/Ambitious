#!/bin/sh
# tests/integ/react.sh -- an app drawn in the browser: tests/pages/react-app.html (react-app.js, over React 18's
# production builds in tests/pages/react/), and react-hydrate.html, the same app as a server sends it, its markup there
# already and hydrated. Each page's console and its text (`ambitious text`) must be Chromium's exactly
# (tests/pages/react-*.chromium and .text, written by tools/bench/text-references.sh): as loaded, then after a user's
# clicks and keys (tests/integ/react.actions). Then the consoles again with a collection at every moment the engine may
# collect: what React keeps on elements and in closures lives as long as it does in a browser.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-react.XXXXXX")
export AMB_WORK=$work
pages="$AMB_ROOT/tests/pages"
eval "set -- $(cat "$AMB_ROOT/tests/integ/react.actions")"
console() { sed -n -e 's/^console [a-z]* *\[[0-9.]*\] //p' "$1"; sed -n -e 's/^error *[a-z]* *\[[0-9.]*\] /error: /p' "$1"; }
amb() { (ulimit -v 4000000; timeout 120 sh "$AMB_ROOT/bin/ambitious" "$@" < /dev/null 2>&1); }
same() {   # what it is, Chromium's, ours
  if cmp -s "$2" "$3"; then echo "$1: the same $(wc -l < "$3" | tr -d ' ') lines"
  else echo "$1: differs"; diff "$2" "$3"; fi
}
for p in react-app react-hydrate; do
  amb script "$pages/$p.html" > "$work/raw"
  console "$work/raw" > "$work/c"
  same "$p, its console" "$pages/$p.chromium" "$work/c"
  amb text "$pages/$p.html" | sed -e "s|file://$AMB_ROOT/|file:///ROOT/|" > "$work/t"
  same "$p, its text" "$pages/$p.text" "$work/t"
  amb "$@" script "$pages/$p.html" > "$work/raw"
  console "$work/raw" > "$work/c"
  same "$p used, its console" "$pages/$p.used.chromium" "$work/c"
  amb "$@" text "$pages/$p.html" | sed -e "s|file://$AMB_ROOT/|file:///ROOT/|" > "$work/t"
  same "$p used, its text" "$pages/$p.used.text" "$work/t"
  (AMB_GC_STRESS=1; export AMB_GC_STRESS; amb "$@" script "$pages/$p.html") > "$work/raw"
  console "$work/raw" > "$work/c"
  same "$p used, a collection at every moment" "$pages/$p.used.chromium" "$work/c"
done
rm -rf "$work"
