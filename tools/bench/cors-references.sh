#!/bin/sh
# tools/bench/cors-references.sh [PAGE...] -- Chromium's side of tests/integ/script-cors: each
# page's console at tests/net/cors.js's two origins, a line `-- requests', then what the server
# was asked, both as tests/net/corscanon.sh writes them, into tests/pages/PAGE.chromium; for
# PAGE.h2 the same page over HTTP/2 (whose responses have no words for their status); cors-file
# read from a file; cors-hostile's console alone. All of them by default. Review the diff before keeping it.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
pages=$AMB_ROOT/tests/pages
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-cref.XXXXXX")
unset http_proxy HTTP_PROXY https_proxy HTTPS_PROXY no_proxy NO_PROXY
sh "$AMB_ROOT/tests/net/certs.sh" "$work/ca"
AMB_SPKI=$(cat "$work/ca/spki")
export AMB_SPKI
for p in ${*:-cors cors.h2 cors-credentials cors-preflight cors-preflight.h2 cors-xhr cors-xhr.h2 cors-redirects cors-elements fetch-objects fetch-cache cors-file cors-hostile}; do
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
  if [ "$name" = cors-file ]; then
    mkdir -p "$work/site"
    for f in cors-file.html cors-file.js cors-lib.js; do sed -e "s/PORTA/$a/g" -e "s/PORTB/$b/g" "$pages/$f" > "$work/site/$f"; done
    url=file://$work/site/cors-file.html
  fi
  node "$AMB_ROOT/tools/bench/console-actions.js" "$url" --until 'done' < /dev/null > "$work/console"
  [ "$name" != cors-hostile ] || : > "$work/log"
  { sh "$AMB_ROOT/tests/net/corscanon.sh" console "$a" "$b" "$c" "$work/site" < "$work/console"
    echo "-- requests"
    sh "$AMB_ROOT/tests/net/corscanon.sh" log "$a" "$b" "$c" "$work/site" < "$work/log"; } > "$pages/$p.chromium" && echo "wrote $p.chromium"
  kill $pid
done
rm -rf "$work"
