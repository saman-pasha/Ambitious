#!/bin/sh
# tests/integ/script-events.sh -- event targets, events and their dispatch as Chromium has them (src/script/events.c):
# each page's console against Chromium's, line for line (tests/pages/NAME.chromium, written by tools/bench/console.js).
#   events-target: EventTarget as a constructor and a base class; a listener's options and conversions, what is read of
#     them and when; duplicates, once, handleEvent, listeners added and removed while others run, their order at the
#     target, what a listener throws, passive listeners and which are so by default;
#   events-path: an event's members before, while and after it is dispatched; the path through the document and through
#     shadow trees, open, closed, nested, slotted; the target and the related target at each step; window.event.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-sev.XXXXXX")
export AMB_WORK=$work
amb() { sh "$AMB_ROOT/bin/ambitious" "$@" < /dev/null 2>&1 | sed "s|$AMB_ROOT|ROOT|g"; }
pages="$AMB_ROOT/tests/pages"
# a page's console as Chromium's is written: its messages, then its uncaught errors
console() { amb script "$1" > "$work/s.txt"; sed -n -e 's/^console [a-z]* *\[[0-9]*\] //p' "$work/s.txt"; sed -n -e 's/^error *[a-z]* *\[[0-9]*\] /error: /p' "$work/s.txt"; }
for p in events-target events-path; do
  echo "-- the $p page's console, against Chromium's:"
  console "$pages/$p.html" > "$work/c.txt"
  if cmp -s "$pages/$p.chromium" "$work/c.txt"; then echo "the same $(wc -l < "$work/c.txt" | tr -d ' ') lines"
  else diff "$pages/$p.chromium" "$work/c.txt"; fi
done
rm -rf "$work"
