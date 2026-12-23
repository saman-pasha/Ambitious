#!/bin/sh
# tests/integ/script-url.sh -- URL, URLSearchParams, location and the links' parts (src/script/url.c,
# pairs.c, location.c, links.c): pages served by tests/net/cors.js. Each page's console must be
# Chromium's line for line (tests/pages/PAGE.chromium, written by tools/bench/cors-references.sh):
#   url-api: the constructor and what it refuses, every part read and set, canParse, parse, the
#     interface's own shape, subclasses;
#   url-params: URLSearchParams from each kind of value, changed, sorted, gone through while it
#     changes, tied to its URL both ways; a request's body; the iterators of Headers and FormData;
#   url-location: the object, its members, what each refuses, its fragment, popstate, hashchange;
#   url-links: the parts of what an a or area names, read and set; what is no URL, in messages.
# Each of them once more with a collection at every chance.
# Then url-nav: each way to assign location or one of its parts, and the document it asks for
# (url-nav.chromium, by tools/bench/navs.js); and a URL of 10 MB, its parts, its list and its
# link, under a memory limit. As a program uses the two they are held to node's answers
# (url-program.js in a page; url-program.node: TZ=UTC node tests/pages/url-program.js).
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-url.XXXXXX")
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
for p in url-api url-params url-location url-links; do
  : > "$work/log"
  amb script "http://127.0.0.1:$a/$p.html" > "$work/raw"
  { console "$work/raw" | canon console; echo "-- requests"; canon log < "$work/log"; } > "$work/$p.ours"
  if cmp -s "$pages/$p.chromium" "$work/$p.ours"; then echo "$p: the same $(sed '/^-- requests$/,$d' "$work/$p.ours" | wc -l | tr -d ' ') lines"
  else echo "$p: differs"; diff "$pages/$p.chromium" "$work/$p.ours"; fi
  again "$p"
done
sed 's/ .*//' "$pages/url-nav.chromium" | while read -r sel; do
  : > "$work/log"
  amb --click "$sel" script "http://127.0.0.1:$a/url-nav.html" > "$work/raw"
  went=$(sed -n -e 's/ |.*//' -e "s|^A GET /|http://127.0.0.1:$a/|p" "$work/log" | sed 1d)
  # (a host's name that is this machine's under another name: the log has the path alone)
  [ "$sel" != '#b7' ] || went=$(echo "$went" | sed 's|//127\.0\.0\.1:|//localhost:|')
  echo "$sel ${went:--}"
done | canon console > "$work/nav"
if cmp -s "$pages/url-nav.chromium" "$work/nav"; then echo "url-nav: each of $(wc -l < "$work/nav" | tr -d ' ') assignments leads where Chromium's does"
else echo "url-nav: differs"; diff "$pages/url-nav.chromium" "$work/nav"; fi
amb script "http://127.0.0.1:$a/url-program.html" > "$work/raw"
console "$work/raw" > "$work/program"
if cmp -s "$pages/url-program.node" "$work/program"; then echo "url-program: the same $(wc -l < "$work/program" | tr -d ' ') lines as node's"
else echo "url-program: differs from node's"; diff "$pages/url-program.node" "$work/program"; fi
echo "-- a URL of 10 MB, under a limit of 4 GB:"
amb script "http://127.0.0.1:$a/url-hostile.html" > "$work/raw"
console "$work/raw" | canon console | cut -c1-200
kill $pid
rm -rf "$work"
