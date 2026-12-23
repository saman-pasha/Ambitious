#!/bin/sh
# tests/integ/script-base.sh -- the document's base URL (HTML 2.4.3): pages served by
# tests/net/cors.js, whose paths with a part `at' answer whatever is asked there. Each page's
# console must be Chromium's line for line, and the requests the server had Chromium's, header for
# header (tests/pages/PAGE.chromium, written by tools/bench/cors-references.sh):
#   base: all a document names, before its base element and after it, and what a script asks for;
#   base-script: a base made, changed and taken away by a script; those that do not count (in a
#     shadow tree, a template, of SVG) or are refused (data:, javascript:); with history's URLs and
#     fragments;
#   base-modules: import maps' addresses, module scripts' own base;
#   base-frames: an about:srcdoc or about:blank frame's, its parent's as it was made; what each
#     member that is a URL gives for an empty attribute, one that is no URL, one absent;
#   base-moved: a base changed as the page is read, its later parts asked for anew; a classic
#     script's import()s, whose base is the script's.
# Each of them once more with a collection at every chance.
# Then base-nav: each link and form clicked, where the page went (base-nav.chromium, by
# tools/bench/navs.js; the base elements' target too), and base-local: a page served over http:
# whose base is a file:, which reads none of the files it names.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-base.XXXXXX")
unset http_proxy HTTP_PROXY https_proxy HTTPS_PROXY no_proxy NO_PROXY
export AMB_WORK=$work
pages="$AMB_ROOT/tests/pages"
node "$AMB_ROOT/tests/net/cors.js" --log "$work/log" "$pages" > "$work/ports" 2> "$work/serve.err" &
pid=$!
i=0
while [ ! -s "$work/ports" ] && [ $i -lt 80 ]; do sleep 0.1; i=$((i + 1)); done
read -r a b c < "$work/ports"
canon() { sh "$AMB_ROOT/tests/net/corscanon.sh" "$1" "$a" "$b" "$c"; }
console() { sed -n -e 's/^console [a-z]* *\[[0-9.]*\] //p' "$1"; sed -n -e 's/^error *[a-z]* *\[[0-9.]*\] /error: /p' "$1"; }
amb() { (ulimit -v 4000000; timeout 120 sh "$AMB_ROOT/bin/ambitious" "$@" < /dev/null 2>&1); }
again() {   # the page $1's console once more, with a collection at every moment the engine may collect
  (AMB_GC_STRESS=1; export AMB_GC_STRESS; amb script "http://127.0.0.1:$a/$1.html") > "$work/raw"
  console "$work/raw" | canon console > "$work/gc"
  sed '/^-- requests$/,$d' "$work/$1.ours" > "$work/once"
  if ! cmp -s "$work/once" "$work/gc"; then echo "$1, with a collection at every chance: differs"; diff "$work/once" "$work/gc" | head -20; fi
}
for p in base base-script base-modules base-frames base-moved; do
  : > "$work/log"
  amb script "http://127.0.0.1:$a/$p.html" > "$work/raw"
  { console "$work/raw" | canon console; echo "-- requests"; canon log < "$work/log"; } > "$work/$p.ours"
  if cmp -s "$pages/$p.chromium" "$work/$p.ours"; then echo "$p: the same $(sed '/^-- requests$/,$d' "$work/$p.ours" | wc -l | tr -d ' ') lines, $(sed '1,/^-- requests$/d' "$work/$p.ours" | wc -l | tr -d ' ') requests"
  else echo "$p: differs"; diff "$pages/$p.chromium" "$work/$p.ours"; fi
  again "$p"
done
sed 's/ .*//' "$pages/base-nav.chromium" | while read -r sel; do
  : > "$work/log"
  amb --click "$sel" script "http://127.0.0.1:$a/base-nav.html" > "$work/raw"
  went=$(sed -n -e 's/ |.*//' -e "s|^A GET /|http://127.0.0.1:$a/|p" "$work/log" | sed 1d)
  echo "$sel ${went:--}"
done | canon console > "$work/nav"
if cmp -s "$pages/base-nav.chromium" "$work/nav"; then echo "base-nav: each of $(wc -l < "$work/nav" | tr -d ' ') clicks leads where Chromium's does"
else echo "base-nav: differs"; diff "$pages/base-nav.chromium" "$work/nav"; fi
echo "-- one of them, as the reasoner has it: where it leads, its target the base element's"
amb --click '#plain' query "http://127.0.0.1:$a/base-nav.html" "script_navigation(N, C, M, U), script_navigation_target(N, T)" | canon console
echo "-- a page served over http: with a file: base (base-local.html): none of the files it names is read"
root() { sed -e "s|$pages|ROOT|g"; }
amb load "http://127.0.0.1:$a/base-local.html" | awk '{ print $1, $2, $5 }' | canon console | root | cut -c1-90
amb script "http://127.0.0.1:$a/base-local.html" > "$work/raw"
console "$work/raw" | canon console | root
kill $pid
rm -rf "$work"
