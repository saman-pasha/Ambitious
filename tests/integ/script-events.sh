#!/bin/sh
# tests/integ/script-events.sh -- event targets, events and their dispatch (src/script/events.c),
# DOMException (src/script/exception.c), AbortController and AbortSignal (src/script/abort.c),
# and the requests they end (src/script/fetch.c), as Chromium has them: each page's console
# against Chromium's, line for line (tests/pages/NAME.chromium, by tools/bench/script-references.sh).
#   events-target: EventTarget as a constructor and a base class; a listener's options and
#     conversions, what is read of them and when; duplicates, once, handleEvent, listeners
#     added and removed while others run, their order at the target, what a listener throws,
#     passive listeners and which are so by default;
#   events-path: an event's members before, while and after it is dispatched; the path
#     through the document and through shadow trees, open, closed, nested, slotted; the
#     target and the related target at each step; window.event;
#   events-exception: DOMException and QuotaExceededError, their conversions, codes, place
#     under Error, and the refusals of the DOM and the bindings, each one of them;
#   events-abort: AbortController and AbortSignal, abort(), timeout(), any(), a reason,
#     listeners added with a signal;
#   events-net, served by tests/integ/script-serve.py: fetch, Request and Response with a
#     signal aborted before, while and after the answer came; XMLHttpRequest's abort() and
#     timeout, each with its events in their order.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-sev.XXXXXX")
unset http_proxy HTTP_PROXY https_proxy HTTPS_PROXY no_proxy NO_PROXY
export AMB_WORK=$work
pages="$AMB_ROOT/tests/pages"
amb() { sh "$AMB_ROOT/bin/ambitious" "$@" < /dev/null 2>&1 | sed "s|$AMB_ROOT|ROOT|g"; }
# a page's console as Chromium's is written: its messages, then its uncaught errors
console() { amb script "$1" > "$work/s.txt"; sed -n -e 's/^console [a-z]* *\[[0-9]*\] //p' "$work/s.txt"; sed -n -e 's/^error *[a-z]* *\[[0-9]*\] /error: /p' "$work/s.txt"; }
same() {
  echo "-- the $1 page's console, against Chromium's:"
  console "$2" > "$work/c.txt"
  if cmp -s "$pages/$1.chromium" "$work/c.txt"; then echo "the same $(wc -l < "$work/c.txt" | tr -d ' ') lines"
  else diff "$pages/$1.chromium" "$work/c.txt"; fi
}
for p in events-target events-path events-exception events-abort; do same "$p" "$pages/$p.html"; done
python3 "$AMB_ROOT/tests/integ/script-serve.py" "$pages" > "$work/port" 2> "$work/serve.err" &
pid=$!
i=0
while [ ! -s "$work/port" ] && [ $i -lt 240 ]; do sleep 0.25; i=$((i + 1)); done
port=$(head -1 "$work/port")
same events-net "http://127.0.0.1:$port/events-net.html"
kill $pid
rm -rf "$work"
