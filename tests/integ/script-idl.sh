#!/bin/sh
# tests/integ/script-idl.sh -- the Web's interfaces as Chromium's bindings make them (src/script/idl.c and the tables
# of src/script/idl): each page's console against Chromium's, line for line (tests/pages/NAME.chromium, written by
# tools/bench/console.js). What there is of them, name by name, is tests/integ/idl.sh's.
#   idl-shadow: an element's own property found before its interface's, a class's accessors and methods, a prototype
#     patched, one put between, `in` and for...in, Object.prototype.toString of each kind of object, the chain;
#   idl-lookup: the same against every kind of member (attribute, reflected one, handler, method, constant), class
#     fields, prototypes changed and put back, objects over a node, Reflect with other receivers, proxies, `with`,
#     JSON, descriptors, own names, symbols, what is read-only, constructors, too few arguments and of another type;
#   idl-kinds: every tag's interface, and each kind of object's tag, chain, constructor and own names;
#   idl-names: indexes and names: lists, collections, forms, select, dataset, class lists, storage, styles, computed
#     styles, rules; written, deleted and defined, in sloppy and strict code; freezing; the same object each time;
#   idl-window: the window's descriptors, a script's var, let and function of the same names, what an assignment
#     replaces, handlers, a frame's window and its interfaces;
#   idl-events: each event's constructor, its dictionary read in Web IDL's order, converted and refused;
#   idl-custom: custom elements and customised built-ins over the interfaces, mixins, private names, classes by hand;
#   idl-pairs: a FormData's and a Headers' iterators: their prototype, their steps, what is put and taken meanwhile;
#   idl-net: the network's interfaces: chains, descriptors, receivers, own properties, patches, classes that extend them,
#     handlers, the promises that reject in place of an error;
#   idl-fetch: what their dictionaries and late changes are refused with, and when a body's reading is told;
#   idl-conversions: a value no conversion takes, in the words of the member it was given to;
#   idl-setters: attributes that write to an attribute of their object, those lenient of their receiver, what each value
#     becomes, the document's title and body, timers given text.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-sidl.XXXXXX")
export AMB_WORK=$work
amb() { sh "$AMB_ROOT/bin/ambitious" "$@" < /dev/null 2>&1 | sed "s|$AMB_ROOT|ROOT|g"; }
pages="$AMB_ROOT/tests/pages"
# a page's console as Chromium's is written: its messages, then its uncaught errors
console() { amb script "$1" > "$work/s.txt"; sed -n -e 's/^console [a-z]* *\[[0-9]*\] //p' "$work/s.txt"; sed -n -e 's/^error *[a-z]* *\[[0-9]*\] /error: /p' "$work/s.txt"; }
for p in idl-shadow idl-lookup idl-kinds idl-names idl-window idl-events idl-custom idl-pairs idl-net idl-fetch idl-conversions idl-setters; do
  echo "-- the $p page's console, against Chromium's:"
  console "$pages/$p.html" > "$work/c.txt"
  if cmp -s "$pages/$p.chromium" "$work/c.txt"; then echo "the same $(wc -l < "$work/c.txt" | tr -d ' ') lines"
  else diff "$pages/$p.chromium" "$work/c.txt"; fi
done
rm -rf "$work"
