#!/bin/sh
# page-text.sh URL -- a web page's text as it is drawn once its scripts have run, a line of its layout a line.
# Exit: 0 printed, 2 not loaded (why, on stderr), 3 not a page (its type, on stderr), 124 stopped after 90 s.
A=${AMBITIOUS:-$HOME/Projects/GitHub/Ambitious/bin/ambitious}; O=$(mktemp) || exit 1; trap 'rm -f "$O"' EXIT
AMB_NET_TIMEOUT=${AMB_NET_TIMEOUT:-20000} timeout 90 "$A" query "$1" \
  '( net_resource(_, _, document, ok, _, Type, _) ; [L,X,W,T] = [L,X,W,T], layout_text(_,L,_,T,X,_,W,_) )' > "$O" || exit $?
Y=$(sed -n "1,/^Type = /s/^Type = '\{0,1\}\([^';, ]*\).*/\1/p" "$O" | head -1)
case $Y in text/*|*/json|*+json|*xml) ;; *) echo "page-text.sh: $1 is ${Y:-of no type}, not a page" >&2; exit 3 ;; esac
awk '/^Type = _/ { i = index($0, ", X = "); j = index($0, ", W = "); k = index($0, ", T = "); if (!i || !j || !k) next
  l = substr($0, 1, i); sub(/.*L = /, "", l); x = substr($0, i + 6, j - i - 6) + 0; w = substr($0, j + 6, k - j - 6) + 0; t = substr($0, k + 6)
  if (t ~ /^\047.*\047$/) { t = substr(t, 2, length(t) - 2); gsub(/\\\047/, "\047", t); gsub(/\\\\/, "\\", t) }
  if (n++) printf "%s", (l != last ? "\n" : (x - end > 0.5 ? " " : ""))
  printf "%s", t; last = l; end = x + w } END { if (n) print "" }' "$O"
