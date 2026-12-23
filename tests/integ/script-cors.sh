#!/bin/sh
# tests/integ/script-cors.sh -- what a page's scripts get of another origin, and what it is
# asked: the pages of tests/pages served at two origins by tests/net/cors.js (two ports are two
# origins), over HTTP/1.1 and over HTTP/2. Each page's console must be Chromium's line for line,
# and the requests the servers had Chromium's, header for header (tests/pages/PAGE.chromium,
# written by tools/bench/cors-references.sh):
#   cors: every way an Access-Control-Allow-Origin can be there or not, the headers another
#     origin exposes, the modes of a request, redirects within and across the origins;
#   cors-credentials: cookies by the credentials mode, the wildcard refused, redirect modes;
#   cors-preflight: methods and headers asked about first, the answers that refuse them, how
#     long an answer holds;
#   cors-xhr: XMLHttpRequest's events, headers, withCredentials and upload;
#   cors-redirects: requests that fail, and what goes past a redirect;
#   cors-elements: scripts, module scripts, sheets and fonts;
#   fetch-objects: Headers, Request and Response, and the names a script may not send;
#   fetch-cache: the cache modes, over a profile's cache;
#   cors-file: a page read from a file;
#   cors-hostile (its console alone): heads of a megabyte, tens of thousands of lines, redirects
#     without end, bodies that lie about their length -- under a memory limit.
# Then what the reasoner has of the requests refused; a page served over http: that names local
# files every way it can, and reads none; and URLs longer than the loader reads.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-cors.XXXXXX")
unset http_proxy HTTP_PROXY https_proxy HTTPS_PROXY no_proxy NO_PROXY
export AMB_WORK=$work
pages="$AMB_ROOT/tests/pages"
sh "$AMB_ROOT/tests/net/certs.sh" "$work/ca"
export SSL_CERT_FILE="$work/ca/ca.crt"
pid=
# the two servers started anew (each page's counts and log its own): a, b and c their ports
start() {
  [ -z "$pid" ] || kill $pid
  rm -f "$work/ports" "$work/log"
  : > "$work/log"
  node "$AMB_ROOT/tests/net/cors.js" "$@" --log "$work/log" "$pages" > "$work/ports" 2> "$work/serve.err" &
  pid=$!
  i=0
  while [ ! -s "$work/ports" ] && [ $i -lt 80 ]; do sleep 0.1; i=$((i + 1)); done
  read -r a b c < "$work/ports"
}
canon() { sh "$AMB_ROOT/tests/net/corscanon.sh" "$1" "$a" "$b" "$c" "$work/site"; }
console() { sed -n -e 's/^console [a-z]* *\[[0-9]*\] //p' "$1"; sed -n -e 's/^error *[a-z]* *\[[0-9]*\] /error: /p' "$1"; }
for p in cors cors.h2 cors-credentials cors-preflight cors-preflight.h2 cors-xhr cors-xhr.h2 cors-redirects cors-elements fetch-objects fetch-cache cors-file cors-hostile; do
  name=${p%.h2}
  if [ "$p" = "$name" ]; then start; url=http://127.0.0.1:$a/$name.html
  else start --tls "$work/ca/pool.crt" "$work/ca/pool.key"; url=https://127.0.0.1:$a/$name.html; fi
  if [ "$name" = cors-file ]; then
    mkdir -p "$work/site"
    for f in cors-file.html cors-file.js cors-lib.js; do sed -e "s/PORTA/$a/g" -e "s/PORTB/$b/g" "$pages/$f" > "$work/site/$f"; done
    url=file://$work/site/cors-file.html
  fi
  profile=; [ "$name" = fetch-cache ] && profile="--profile $work/profile"
  (ulimit -v 4000000; timeout 120 sh "$AMB_ROOT/bin/ambitious" $profile script "$url" > "$work/raw" 2>&1)
  [ "$name" != cors-hostile ] || : > "$work/log"
  { console "$work/raw" | canon console; echo "-- requests"; canon log < "$work/log"; } > "$work/$p.ours"
  if cmp -s "$pages/$p.chromium" "$work/$p.ours"; then echo "$p: the same $(sed '/^-- requests$/,$d' "$work/$p.ours" | wc -l | tr -d ' ') lines, $(sed '1,/^-- requests$/d' "$work/$p.ours" | wc -l | tr -d ' ') requests"
  else echo "$p: differs"; diff "$pages/$p.chromium" "$work/$p.ours"; fi
done
start
echo "-- what the reasoner has of the requests CORS and their modes refused (cors-credentials.html):"
facts() { sh "$AMB_ROOT/bin/ambitious" "$1" "http://127.0.0.1:$a/$2" $3 2>&1 | canon console; }
facts query cors-credentials.html "net_cors_refused(R,W)" | sed -e 's/^R = [^ ]* W = //' | LC_ALL=C sort -u
facts advise cors-credentials.html | grep request_blocked | head -3
echo "-- a page served over http: that names local files (cors-local.html): none is read"
local_page() { sed -e "s|$pages|ROOT|g"; }
sh "$AMB_ROOT/bin/ambitious" load "http://127.0.0.1:$a/cors-local.html" | awk '{ print $1, $2, $5 }' | canon console | local_page | cut -c1-90
sh "$AMB_ROOT/bin/ambitious" script "http://127.0.0.1:$a/cors-local.html" > "$work/raw" 2>&1
console "$work/raw" | canon console | local_page
facts advise cors-local.html | grep 'frame_\|style_image' | local_page
echo "-- URLs longer than the loader reads (cors-long.html), and what the server was asked:"
: > "$work/log"
(ulimit -v 4000000; timeout 120 sh "$AMB_ROOT/bin/ambitious" script "http://127.0.0.1:$a/cors-long.html" > "$work/raw" 2>&1)
console "$work/raw" | canon console | cut -c1-120
awk '/r\/x/ { print $2, length($3) }' "$work/log"
kill $pid
rm -rf "$work"
