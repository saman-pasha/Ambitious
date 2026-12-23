#!/bin/sh
# tests/run.sh SUITE [NAME] -- one gate of `make test', run under time caps, or one test
# of it.
#
#   gen      the generated C text (tools/amb ctext) and the reasoning schema of
#            each contract, against tests/golden/
#   exec     each tests/exec/NAME.c built with the modules, run, its output
#            compared with NAME.expect; under valgrind too where it is installed
#   safe     each tests/safe/NAME.c must be REFUSED by cicilang, with the
#            diagnostic NAME.expect names
#   reason   each tests/reason/NAME.pl run by cocolog, its output against NAME.expect
#   integ    each tests/integ/NAME.sh run, its output against NAME.expect
#   js       each tests/js/NAME.js run by the engine (ambitious js), its output
#            against NAME.expect, which V8 wrote (node NAME.js > NAME.expect)
#   html     the HTML fixtures, and html5lib's tests where they are checked out
#
# A suite's tests run side by side, AMB_JOBS at once (one a processor, by default), those
# that took longest the last time first; one that says it runs alone (a line `# alone: why',
# for a test that measures time) runs after them, by itself. Each prints its lines when it is
# done. A RED line names what differs; the exit status is 1 on any RED.
AMB_ROOT=$(cd "$(dirname "$0")/.." && pwd)
. "$AMB_ROOT/toolchain/env.sh"
cd "$AMB_ROOT" || exit 1
B=$AMB_ROOT/build
OUT=$B/test-out
mkdir -p "$OUT"
red=0
pass() { printf 'ok   %s\n' "$1"; }
fail() { printf 'FAIL %s\n' "$1"; red=1; }
CICILANG_FLAGS=$AMB_CICILANG_FLAGS

# where a suite's tests are, a pattern
tests_of() {
  case "$1" in
  gen) echo 'contracts/*.pl' ;; exec) echo 'tests/exec/*.c' ;; safe) echo 'tests/safe/*.c' ;;
  reason) echo 'tests/reason/*.pl' ;; integ) echo 'tests/integ/*.sh' ;; js) echo 'tests/js/*.js' ;;
  html) echo 'tests/html/html5lib.c' ;; *) return 1 ;;
  esac
}

# the test n of a suite, its file t
one() {
  suite=$1 t=$2 n=$(basename "$2") n=${n%.*}
  case "$suite" in
  gen)
    for kind in ctext schema; do
      want=tests/golden/$n.$kind
      got=$OUT/$n.$kind
      sh tools/amb "$kind" "$n" > "$got" 2>&1
      if [ ! -f "$want" ]; then fail "$n $kind: no golden at $want (make golden writes it)"
      elif cmp -s "$want" "$got"; then pass "$n $kind matches its golden"
      else fail "$n $kind differs from its golden:"; diff "$want" "$got" | head -20; fi
    done ;;
  exec)
    if ! timeout 300 "$AMB_CICILANG" $CICILANG_FLAGS "$t" $AMB_OBJS -o "$B/test-$n" > "$OUT/$n.build" 2>&1 < /dev/null; then
      fail "$n does not build:"; head -5 "$OUT/$n.build"; return
    fi
    timeout 120 "$B/test-$n" > "$OUT/$n.out" 2>&1 < /dev/null
    if cmp -s "tests/exec/$n.expect" "$OUT/$n.out"; then pass "$n prints its .expect"
    else fail "$n differs from its .expect:"; diff "tests/exec/$n.expect" "$OUT/$n.out" | head -20; fi
    if command -v valgrind > /dev/null 2>&1; then
      if timeout 300 valgrind -q --leak-check=full --errors-for-leak-kinds=all --error-exitcode=9 "$B/test-$n" > /dev/null 2> "$OUT/$n.vg" < /dev/null; then
        pass "$n under valgrind: no error, no leak"
      else fail "$n under valgrind:"; head -10 "$OUT/$n.vg"; fi
    fi ;;
  safe)
    want=$(cat "tests/safe/$n.expect")
    if timeout 300 "$AMB_CICILANG" $CICILANG_FLAGS -fsyntax-only "$t" > "$OUT/$n.safe" 2>&1 < /dev/null; then
      fail "$n was accepted: it must be refused with '$want'"
    elif grep -qF -- "$want" "$OUT/$n.safe"; then pass "$n refused: $want"
    else fail "$n refused, but not with '$want':"; head -5 "$OUT/$n.safe"; fi ;;
  reason)
    timeout 120 "$AMB_COCOLOG" -s "$t" > "$OUT/$n.reason" 2>&1 < /dev/null
    if cmp -s "tests/reason/$n.expect" "$OUT/$n.reason"; then pass "$n prints its .expect"
    else fail "$n differs from its .expect:"; diff "tests/reason/$n.expect" "$OUT/$n.reason" | head -20; fi ;;
  html)
    if ! timeout 300 "$AMB_CICILANG" $CICILANG_FLAGS -O2 tests/html/html5lib.c $AMB_OBJS -o "$B/test-html5lib" > "$OUT/html5lib.build" 2>&1 < /dev/null; then
      fail "the html5lib runner does not build:"; head -5 "$OUT/html5lib.build"; return
    fi
    timeout 300 "$B/test-html5lib" tests/html/basic.dat > "$OUT/basic.html" 2>&1 < /dev/null
    if cmp -s tests/html/basic.expect "$OUT/basic.html"; then pass "the HTML fixtures: $(tail -1 "$OUT/basic.html")"
    else fail "the HTML fixtures differ from tests/html/basic.expect:"; diff tests/html/basic.expect "$OUT/basic.html" | head -20; fi
    if [ -d "$AMB_HTML5LIB" ]; then
      timeout 600 "$B/test-html5lib" "$AMB_HTML5LIB"/*.dat > "$OUT/html5lib.txt" 2>&1 < /dev/null
      if cmp -s tests/html/html5lib.expect "$OUT/html5lib.txt"; then pass "html5lib: $(tail -1 "$OUT/html5lib.txt")"
      else fail "html5lib's results differ from tests/html/html5lib.expect (a change, better or worse, is recorded there):"; diff tests/html/html5lib.expect "$OUT/html5lib.txt" | head -20; fi
    else
      printf 'SKIP html5lib: no tests at %s (toolchain/bootstrap.sh checks them out; or set AMB_HTML5LIB)\n' "$AMB_HTML5LIB"
    fi ;;
  integ)
    timeout 600 sh "$t" > "$OUT/$n.integ" 2>&1 < /dev/null
    if cmp -s "tests/integ/$n.expect" "$OUT/$n.integ"; then pass "$n prints its .expect"
    else fail "$n differs from its .expect:"; diff "tests/integ/$n.expect" "$OUT/$n.integ" | head -20; fi ;;
  js)
    timeout 120 "$B/ambitious" js "$t" > "$OUT/$n.js.out" 2>&1 < /dev/null
    if cmp -s "tests/js/$n.expect" "$OUT/$n.js.out"; then pass "$n prints what V8 prints"
    else fail "$n differs from V8's output:"; diff "tests/js/$n.expect" "$OUT/$n.js.out" | head -20; fi ;;
  esac
}

pattern=$(tests_of "$1") || { echo "usage: tests/run.sh gen|exec|js|safe|reason|html|integ [NAME]" >&2; exit 2; }
if [ $# -ge 2 ]; then                          # one test: its lines in one write, and its seconds kept
  t=$(echo "$pattern" | sed "s|\\*|$2|")
  [ -e "$t" ] || { echo "tests/run.sh: no $t" >&2; exit 2; }
  said=$OUT/$2.$1.said s=$(date +%s)
  one "$1" "$t" > "$said" 2>&1
  echo "$(($(date +%s) - s))" > "$OUT/$2.$1.secs"
  cat "$said"
  exit "$red"
fi
if [ "$1" = html ]; then one html "$pattern"   # one program, both its runs
else
  beside='' alone=''
  for t in $pattern; do [ -e "$t" ] || continue
    n=$(basename "$t") n=${n%.*}
    if grep -q '^# alone: ' "$t"; then alone="$alone $n"; else beside="$beside $n"; fi
  done
  jobs=${AMB_JOBS:-$(getconf _NPROCESSORS_ONLN 2> /dev/null || echo 2)}
  if [ -n "$beside" ]; then
    for n in $beside; do echo "$(cat "$OUT/$n.$1.secs" 2> /dev/null || echo 999) $n"; done | sort -rn | cut -d' ' -f2 |
      xargs -P "$jobs" -n 1 sh tests/run.sh "$1" || red=1
  fi
  for n in $alone; do sh tests/run.sh "$1" "$n" || red=1; done
fi
if [ "$red" -eq 0 ]; then echo "GREEN: $1"; else echo "RED: $1"; fi
exit "$red"
