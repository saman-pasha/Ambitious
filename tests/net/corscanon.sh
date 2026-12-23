#!/bin/sh
# tests/net/corscanon.sh console|log A B C [DIR] -- what a page of tests/net/cors.js wrote (its
# console, or the server's log) on stdin, as tests/integ/script-cors compares it with Chromium's:
# the ports as PORTA, PORTB and PORTC, DIR (a page read from a file) as DIR, a date as DATE.
# A console's empty lines go (a message of Chromium's that ends in a new line leaves one), and a
# refused font's two (the console here has none for a font). A log's
# lines are sorted, and each line's headers (a browser asks for a page's parts in an order of its
# own); a favicon's goes, what a document is asked with but its method and path, and the kinds of
# image and of document a request accepts that are Chromium's alone.
what=$1; a=$2; b=$3; c=$4; dir=${5:-no such directory}
one() {
  sed -e "s|$dir|DIR|g" -e "s/:$a\b/:PORTA/g" -e "s/:$b\b/:PORTB/g" -e "s/:$c\b/:PORTC/g" -e "s/%3A$a\b/%3APORTA/g" -e "s/%3A$b\b/%3APORTB/g" \
    -e "s/%253A$a\b/%253APORTA/g" -e "s/%253A$b\b/%253APORTB/g" -e 's|https:|http:|g' -e 's/https%3A/http%3A/g' -e 's/https%253A/http%253A/g' \
    -e 's/[A-Z][a-z][a-z], [0-9][0-9] [A-Z][a-z][a-z] 20[0-9][0-9] [0-9:]* GMT/DATE/g' \
    -e 's#image/jxl,image/avif,##' -e 's#,application/signed-exchange;v=b3;q=0.7##'
}
if [ "$what" = console ]; then one | sed -e '/^$/d' -e '/^Access to font at/{N;d}'
else
  one | awk -F ' [|] ' '
    /favicon/ { next }
    /sec-fetch-dest: document/ { print $1; next }
    { n = 0; for (i = 2; i <= NF; i++) h[++n] = $i
      for (i = 2; i <= n; i++) { v = h[i]; for (j = i - 1; j > 0 && h[j] > v; j--) h[j + 1] = h[j]; h[j + 1] = v }
      s = $1; for (i = 1; i <= n; i++) s = s " | " h[i]
      print s }' | LC_ALL=C sort
fi
