#!/bin/sh
# tests/integ/script-parts.sh -- what a page's elements ask for while it lives (src/script/parts.c): parts.html, served by
# tests/net/cors.js. Its links (style sheets, preloads, modulepreload) and images, those of the markup and those that a
# script makes, changes, moves, takes away and turns off; each one's load or error event, its sheet, an image's complete,
# sizes and decode(), step by step. The console must be Chromium's line for line, and what the server was asked, each
# request once, with its headers (tests/pages/parts.chromium, written by tools/bench/cors-references.sh; Chromium says
# besides of each preload that nothing used that nothing did). Then the same with a collection at every chance.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-parts.XXXXXX")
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
for how in "" 1; do
  : > "$work/log"
  (AMB_GC_STRESS=$how; [ -z "$how" ] || export AMB_GC_STRESS; amb script "http://127.0.0.1:$a/parts.html") > "$work/raw"
  { console "$work/raw" | canon console; echo "-- requests"; canon log < "$work/log" | LC_ALL=C sort -u; } > "$work/parts.ours"
  [ -z "$how" ] || echo "-- with a collection at every chance:"
  if cmp -s "$pages/parts.chromium" "$work/parts.ours"; then echo "parts: the same $(sed '/^-- requests$/,$d' "$work/parts.ours" | wc -l | tr -d ' ') lines, the same $(sed '1,/^-- requests$/d' "$work/parts.ours" | wc -l | tr -d ' ') requests"
  else echo "parts: differs"; diff "$pages/parts.chromium" "$work/parts.ours"; fi
done
kill $pid
rm -rf "$work"
