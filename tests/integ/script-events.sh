#!/bin/sh
# tests/integ/script-events.sh -- event targets, events and their dispatch (src/script/events.c),
# the events' interfaces (src/script/eventkinds.c), handlers that are text (src/script/handlers.c),
# what a click does (src/script/activate.c), errors told the page (src/script/errors.c), the
# load events of its parts (src/script/loads.c), DOMException (src/script/exception.c),
# AbortController and AbortSignal (src/script/abort.c), and the requests they end
# (src/script/fetch.c), as Chromium has them: each page's console against Chromium's, line for
# line, each error nothing caught worded as its console words it, with its stack
# (tests/pages/NAME.chromium, by tools/bench/script-references.sh).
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
#   events-create, events-init: document.createEvent by each name Chromium takes, and the
#     methods that initialise what it made (initMouseEvent and its like);
#   events-made, events-given, events-angles: the members of a new event of each interface, by
#     default and as given: conversions, rounding, what one member says of another (which,
#     pageX, wheelDelta, a pen's tilt and its angles);
#   events-types, events-enums, events-inits: every event interface's dictionary: what is read
#     of it, in which order, its members' conversions and Chromium's words when one is refused;
#   events-handlers: el.onclick and its like: what is taken and given back, their place among
#     the listeners, return false; events-scope: a content attribute's function: its name, its
#     text, its scope; events-names: which names are a handler's, of an element, a body, an
#     svg; events-inert: those of templates, of documents that run no script, of trees a script
#     makes; events-broken: texts that do not compile, the window's error handler as text;
#   events-errors: window.onerror, ErrorEvent, reportError(), by what was thrown and where;
#     events-thrown: the words of what is thrown, an error or anything else; events-rejected: unhandledrejection and rejectionhandled, their moment; events-stops,
#     served: the moment of those of the parser's scripts, by where the parser stops;
#     events-cross, served: a script's errors of the page's own origin and of another;
#   events-places: the file, the line and the column an event has of each kind of error (thrown
#     by a script, a native function, an eval, a timer's text, rethrown; of what does not
#     compile); events-texts: of a handler's text, by when its attribute was set;
#     events-inserted: of the scripts a script puts in the page, and their stacks;
#     events-modules: of modules; events-stacks: a DOMException's stack;
#   events-click: a click's activation and its undoing (a checkbox, radios, a label, a link, a
#     button); events-acts: which of nested ones acts; events-disabled: click() at what is
#     disabled; events-loads: load and error at images, sheets and style elements, and the
#     document's own moments; events-message: a window's messages to itself;
#   events-net, served by tests/integ/script-serve.py: fetch, Request and Response with a
#     signal aborted before, while and after the answer came; XMLHttpRequest's abort() and
#     timeout, each with its events in their order.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-sev.XXXXXX")
unset http_proxy HTTP_PROXY https_proxy HTTPS_PROXY no_proxy NO_PROXY
export AMB_WORK=$work
pages="$AMB_ROOT/tests/pages"
port=65536   # none yet
amb() { sh "$AMB_ROOT/bin/ambitious" "$@" < /dev/null 2>&1 | sed -e "s|file://$pages/||g" -e "s|$AMB_ROOT|ROOT|g" -e "s/:$port\b/:PORT/g"; }
# a page's console as Chromium's is written: its messages, then its uncaught errors, the lines
# after the first of each kept
console() {
  amb script "$1" > "$work/s.txt"
  awk -v c="$work/c.txt" -v e="$work/e.txt" '
    BEGIN { printf "" > c; printf "" > e }
    /^console [a-z]+ *\[[0-9.]+\] / { sub(/^console [a-z]+ *\[[0-9.]+\] /, ""); f = c; print > f; next }
    /^error +[a-z]+ *\[[0-9.]+\] / { sub(/^error +[a-z]+ *\[[0-9.]+\] /, "error: "); sub(/ \(line [0-9]+\)$/, ""); f = e; print > f; next }
    /^(script|listen|timer) / || /^[0-9]+ scripts, / { f = ""; next }
    f != "" { print > f }' "$work/s.txt"
  cat "$work/e.txt" >> "$work/c.txt"
}
same() {
  echo "-- the $1 page's console, against Chromium's:"
  console "$2"
  if cmp -s "$pages/$1.chromium" "$work/c.txt"; then echo "the same $(wc -l < "$work/c.txt" | tr -d ' ') lines"
  else diff "$pages/$1.chromium" "$work/c.txt"; fi
}
for p in target path exception abort \
  create init made given angles types enums inits \
  handlers scope names inert broken \
  errors thrown rejected places texts inserted modules stacks \
  click acts disabled loads message; do
  same "events-$p" "$pages/events-$p.html"
done
python3 "$AMB_ROOT/tests/integ/script-serve.py" "$pages" > "$work/port" 2> "$work/serve.err" &
pid=$!
i=0
while [ ! -s "$work/port" ] && [ $i -lt 240 ]; do sleep 0.25; i=$((i + 1)); done
port=$(head -1 "$work/port")
for p in events-net events-cross events-stops; do same "$p" "http://127.0.0.1:$port/$p.html"; done
kill $pid
rm -rf "$work"
