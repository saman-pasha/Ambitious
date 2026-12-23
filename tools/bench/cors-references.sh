#!/bin/sh
# tools/bench/cors-references.sh [PAGE...] -- Chromium's side of tests/integ/script-cors, script-base,
# script-url and script-parts: each page's console at tests/net/cors.js's two origins, a line `-- requests', then
# what the server was asked, both as tests/net/corscanon.sh writes them, into
# tests/pages/PAGE.chromium; for PAGE.h2 the same page over HTTP/2 (whose responses have no words for
# their status); cors-file read from a file; cors-hostile's console alone; of parts each request once, and not what the console says of preloads that nothing used; of base-nav and url-nav
# where each click leads (tools/bench/navs.js). All of them by default. Review the diff before keeping it.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
pages=$AMB_ROOT/tests/pages
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-cref.XXXXXX")
unset http_proxy HTTP_PROXY https_proxy HTTPS_PROXY no_proxy NO_PROXY
sh "$AMB_ROOT/tests/net/certs.sh" "$work/ca"
AMB_SPKI=$(cat "$work/ca/spki")
export AMB_SPKI
canon() { sh "$AMB_ROOT/tests/net/corscanon.sh" "$1" "$a" "$b" "$c" "$work/site"; }
for p in ${*:-cors cors.h2 cors-credentials cors-preflight cors-preflight.h2 cors-xhr cors-xhr.h2 cors-redirects cors-elements fetch-objects fetch-cache cors-file cors-hostile base base-script base-modules base-frames base-moved base-nav url-api url-params url-location url-links url-nav parts}; do
  name=${p%.h2}
  how=http; tls=
  [ "$p" = "$name" ] || { how=https; tls="--tls $work/ca/pool.crt $work/ca/pool.key"; }
  rm -f "$work/ports" "$work/log"
  node "$AMB_ROOT/tests/net/cors.js" $tls --log "$work/log" "$pages" > "$work/ports" &
  pid=$!
  i=0
  while [ ! -s "$work/ports" ] && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
  read -r a b c < "$work/ports"
  url=$how://127.0.0.1:$a/$name.html
  clicks=
  case $name in
    base-nav) for i in before plain self empty hash none query b1 b2 b3 b4 b5 b6 b8 l1 l2 l3 l7 l8 l9 l10 l11; do clicks="$clicks #$i"; done;;
    url-nav) for i in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19; do clicks="$clicks #b$i"; done;;
  esac
  if [ -n "$clicks" ]; then
    node "$AMB_ROOT/tools/bench/navs.js" "$url" $clicks < /dev/null | canon console > "$pages/$p.chromium" && echo "wrote $p.chromium"
    kill $pid
    continue
  fi
  if [ "$name" = cors-file ]; then
    mkdir -p "$work/site"
    for f in cors-file.html cors-file.js cors-lib.js; do sed -e "s/PORTA/$a/g" -e "s/PORTB/$b/g" "$pages/$f" > "$work/site/$f"; done
    url=file://$work/site/cors-file.html
  fi
  node "$AMB_ROOT/tools/bench/console-actions.js" "$url" --until 'done' < /dev/null > "$work/console"
  [ "$name" != cors-hostile ] || : > "$work/log"
  once=cat
  [ "$name" != parts ] || { once="sort -u"; sed -i '/^The resource .* was preloaded using link preload but not used/d' "$work/console"; }
  { canon console < "$work/console"
    echo "-- requests"
    canon log < "$work/log" | LC_ALL=C $once; } > "$pages/$p.chromium" && echo "wrote $p.chromium"
  kill $pid
done
rm -rf "$work"
