#!/bin/sh
# tests/integ/idl.sh -- the interfaces a page's scripts see (src/script/idl.h), name by name: tests/pages/idl.html
# prints them (tools/bench/idl.js wrote it, and says how a line reads).
#   Against tests/ambitious.idl, what it printed when that was last written: a member lost, or come, is seen. A package
#     that adds members, or merges another's, writes it anew, and this gate's .expect (its counts), and reads what it
#     prints then:  sh tests/integ/idl.sh write
#   Against tests/chromium.idl, Chromium's: a member there but not in Chromium, or of another kind, length, value or
#     flags, or in another place among the members both have; an interface of another parent or constructor. Those kept
#     so, each with its reason, are listed at the end of this file (a member, or * for the interface whole). Then how
#     many of Chromium's interfaces there are, and of their members, a constructor counted as one.
#   The tables of src/script generated from the facts (src/script/idl) as they are now: none stale.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-idl.XXXXXX")
export AMB_WORK=$work
cd "$AMB_ROOT" || exit 1
sh bin/ambitious script tests/pages/idl.html < /dev/null 2>&1 | sed -n -e 's/^console [a-z]* *\[[0-9]*\] //p' > "$work/ours"
if [ "$1" = write ]; then
  cp "$work/ours" tests/ambitious.idl; rm -rf "$work"
  sh tests/integ/idl.sh > tests/integ/idl.expect 2>&1 < /dev/null; cat tests/integ/idl.expect; exit 0
fi
echo "-- the interfaces, against those stored (tests/ambitious.idl):"
if cmp -s tests/ambitious.idl "$work/ours"; then echo "the same"
else
  # the members that went and came, an interface a line
  awk 'function set(l, m,   i, n, w) { n = split(l, w, " "); for (i = 1; i <= n; i++) m[w[i]] = 1 }
    NR == FNR { split($0, h, " [:|=] "); old[h[1]] = $0; next }
    { split($0, h, " [:|=] "); k = h[1]; if (!(k in old)) { print "come: " $0; next }
      if (old[k] != $0) { split("", a); split("", b); set(old[k], a); set($0, b); s = k ":"; for (x in a) if (!(x in b)) s = s " -" x; for (x in b) if (!(x in a)) s = s " +" x; print s == k ":" ? k ": another order" : s }
      delete old[k] }
    END { for (k in old) print "gone: " old[k] }' tests/ambitious.idl "$work/ours" | sort | cut -c1-600
fi
echo "-- against Chromium's (tests/chromium.idl): what is beyond it, of another kind, or in another place:"
sed -n '/^# known/,$p' tests/integ/idl.sh | sed -n 's/^#   \([^ ]*\) \([^ ]*\) .*$/\1 \2/p' > "$work/known"
awk -v known="$work/known" '
  function bare(s) { sub(/[=({:].*$/, "", s); return s }
  function say(k, x, what) { if ((k " *") in ok) x = "*"; if ((k " " x) in ok) { used[k " " x] = 1; kept++; return } print k ": " x " " what; bad++ }
  BEGIN { while ((getline l < known) > 0) ok[l] = 1 }
  { l = $0; gsub(/ *[|] */, "|", l); n = split(l, f, "|"); split(f[1], h, " : "); k = h[1] }
  NR == FNR {
    if (n < 2) { alias[k] = 1; next }
    theirs++; parent[k] = h[2]; make[k] = f[2]; if (f[2] ~ /^new/) tn++;
    for (p = 3; p <= 4; p++) { c = split(f[p], w, " "); for (i = 1; i <= c; i++) { x = (p == 3 ? "static." : "") w[i]; at[k, x] = i; kind[k, bare(x)] = x; tn++ } }
    next }
  n < 2 { if (!(k in alias)) say(k, "", "is not in Chromium"); next }
  !(k in parent) { say(k, "", "is not in Chromium"); next }
  { ours++; if (h[2] != parent[k]) say(k, "parent", h[2] " for " parent[k]); if (f[2] == make[k]) on += f[2] ~ /^new/; else if (f[2] ~ /^new/) say(k, "constructor", f[2] " for " make[k]);
    for (p = 3; p <= 4; p++) { last = 0; c = split(f[p], w, " "); for (i = 1; i <= c; i++) { x = (p == 3 ? "static." : "") w[i]; on++;
      if ((k, x) in at) { if (at[k, x] < last) say(k, bare(x), "in another place"); last = at[k, x] }
      else if ((k, bare(x)) in kind) say(k, bare(x), "is " x " for " kind[k, bare(x)]);
      else { say(k, bare(x), "is not in Chromium"); on-- } } } }
  END { if (!bad) print "nothing" (kept ? ", but for " kept " kept so" : ""); for (x in ok) if (!(x in used)) print "kept so for nothing: " x;
    print "-- of Chromium" sprintf("%c", 39) "s: " ours " interfaces of " theirs ", " on " members of " tn }' tests/chromium.idl "$work/ours"
echo "-- the tables generated from the facts (src/script/idl), against the ones committed:"
mkdir -p "$work/gen/idl"
sh tools/gen-idl "$work/gen" > "$work/gen.txt" 2>&1 || cat "$work/gen.txt"
stale=0
for f in idl_table.c $(cd "$work/gen" && ls idl/*.h); do
  cmp -s "$work/gen/$f" "src/script/$f" || { echo "src/script/$f is stale (make idl)"; stale=1; }
done
[ $stale = 0 ] && echo "current"
rm -rf "$work"
exit 0
# known, an interface and a member (or *) a line, then why:
#   Document @@unscopables lists no fullscreen, a member that is not there yet
#   Headers * is src/script/fetch.c's own still, not the table's
#   Request * the same
#   Response * the same
#   XMLHttpRequest * the same
#   ProgressEvent * the same
#   window fetch the same
