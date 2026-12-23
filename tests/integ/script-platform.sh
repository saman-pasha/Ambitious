#!/bin/sh
# tests/integ/script-platform.sh -- the platform's small and basic interfaces, each page's console against Chromium's, line
# for line (tests/pages/NAME.chromium, written by tools/bench/platform-references.sh):
#   platform-small: getRootNode, checkVisibility, webkitMatchesSelector, Image and Option, the document's visibility and
#     prerendering, atob and btoa, queueMicrotask, navigator's plugins and MIME types, the bars, visualViewport,
#     screen.orientation, self, origin and isSecureContext;
#   platform-seen: checkVisibility over the page's boxes, with each of its options;
#   platform-idle: requestIdleCallback: its arguments, the order of its callbacks, their deadlines and time-outs;
#   platform-fonts, -none: document.fonts: the @font-face rules' faces, check(), load(), ready, iteration, its events;
#   platform-hit: elementFromPoint and elementsFromPoint, a grid of points over every kind of box;
# then the pages tests/net/platform.js serves:
#   platform-policy: document.featurePolicy and an iframe's, of a page without a Permissions-Policy header and of one with,
#     over frames of its own origin, another's and a sandboxed one's, each saying what it may;
# then what would eat a careless engine's memory or time, each run within 3 GB of address space.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-plat.XXXXXX")
unset http_proxy HTTP_PROXY https_proxy HTTPS_PROXY no_proxy NO_PROXY
export AMB_WORK=$work
pages=$AMB_ROOT/tests/pages
# a page's console as Chromium's is written: its messages, then its uncaught errors; what Chromium says of a font that did
# not load left out (its decoder's own words)
console() {
  sh "$AMB_ROOT/bin/ambitious" script "$1" < /dev/null 2>&1 | sed -e "s|$AMB_ROOT|ROOT|g" > "$work/s.txt"
  { sed -n -e 's/^console [a-z]* *\[[0-9.]*\] //p' "$work/s.txt"; sed -n -e 's/^error *[a-z]* *\[[0-9.]*\] /error: /p' "$work/s.txt"; } | grep -v '^Failed to load resource: net::ERR_FILE_NOT_FOUND$'
}
same() {   # the name its reference has
  if cmp -s "$pages/$1.chromium" "$work/c.txt"; then echo "the same $(wc -l < "$work/c.txt" | tr -d ' ') lines"
  else diff "$pages/$1.chromium" "$work/c.txt"; fi
}
for p in platform-small platform-seen platform-idle platform-fonts platform-fonts-none platform-hit; do
  echo "-- the $p page's console, against Chromium's:"
  console "$pages/$p.html" > "$work/c.txt"
  same "$p"
done
node "$AMB_ROOT/tests/net/platform.js" "$pages" > "$work/port" 2> "$work/serve.err" &
pid=$!
i=0
while [ ! -s "$work/port" ] && [ $i -lt 240 ]; do sleep 0.25; i=$((i + 1)); done
port=$(head -1 "$work/port")
served() {   # its reference's name, the page's path and query
  echo "-- the $1 page's console, served, against Chromium's:"
  console "http://127.0.0.1:$port/$2" | sed -e "s/:$port\b/:PORT/g" > "$work/c.txt"
  same "$1"
}
served platform-policy platform-policy.html
served platform-policy-header "$(cat "$pages/platform-policy-header.query")"
kill $pid
echo "-- 50 MB through atob and back, 3 GB of address space:"
(ulimit -v 3000000; timeout 300 sh "$AMB_ROOT/bin/ambitious" script "$pages/platform-atob.html" < /dev/null 2>&1) | sed -n -e 's/^console [a-z]* *\[[0-9.]*\] //p'
rm -rf "$work"
