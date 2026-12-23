#!/bin/sh
# tools/bench/platform-references.sh [NAME...] -- the Chromium references of tests/integ/script-platform.sh's pages written
# again, all of them or those named: each tests/pages/NAME.chromium, the page's console (tools/bench/console.js for one read
# from its file, tools/bench/console-actions.js for one tests/net/platform.js serves, the port written PORT). Review the
# diff before keeping it.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
pages=$AMB_ROOT/tests/pages
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-prefs.XXXXXX")
unset http_proxy HTTP_PROXY https_proxy HTTPS_PROXY no_proxy NO_PROXY
want=" $* "
asked() { [ "$want" = "  " ] || case "$want" in *" $1 "*) true ;; *) false ;; esac; }
wrote() { cp "$work/out" "$pages/$1.chromium" && echo "wrote $1.chromium"; }
for p in platform-small platform-seen platform-idle platform-fonts platform-fonts-none platform-hit; do
  asked "$p" || continue
  node "$AMB_ROOT/tools/bench/console.js" "$pages/$p.html" | grep -v '^Failed to load resource: net::ERR_FILE_NOT_FOUND$\|^Failed to decode downloaded font: \|^OTS parsing error: ' > "$work/out"
  wrote "$p"
done
node "$AMB_ROOT/tests/net/platform.js" "$pages" > "$work/port" 2> "$work/serve.err" &
pid=$!
i=0
while [ ! -s "$work/port" ] && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
port=$(head -1 "$work/port")
served() {   # its name, the page's path and query
  asked "$1" || return 0
  node "$AMB_ROOT/tools/bench/console-actions.js" "http://127.0.0.1:$port/$2" | sed -e "s/:$port\b/:PORT/g" > "$work/out"
  wrote "$1"
}
served platform-policy platform-policy.html
served platform-policy-header "$(cat "$pages/platform-policy-header.query")"
kill $pid
rm -rf "$work"
