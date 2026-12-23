#!/bin/sh
# tests/integ/documents.sh -- a document that is not HTML, opened as a page (src/shell/document.c): each file of
# tests/pages/docs served as each type of tests/integ/documents.list, and read from the disk. Its title, its tree and its
# text (ambitious parse, ambitious text) must be those Chromium gives it (tests/pages/documents.chromium, written by
# tools/bench/text-references.sh): a text in a pre, JSON, an image's document, a film's; and what Chromium saves is
# no page: `ambitious text` says its type and ends with 3. An image or a film has no text, which is the same error.
# Then such documents in frames, and what the loader has of an image's document: the image it came as, not asked for
# again. The server's port is written PORT.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/amb-docs.XXXXXX")
unset http_proxy HTTP_PROXY https_proxy HTTPS_PROXY no_proxy NO_PROXY
export AMB_WORK=$work
docs="$AMB_ROOT/tests/pages/docs"
node "$AMB_ROOT/tests/net/docserve.js" "$docs" > "$work/port" 2> "$work/serve.err" &
pid=$!
i=0
while [ ! -s "$work/port" ] && [ $i -lt 80 ]; do sleep 0.1; i=$((i + 1)); done
port=$(cat "$work/port")
canon() { sed -e "s|$docs/|/ROOT/docs/|g" -e "s/:$port\b/:PORT/g"; }
amb() { sh "$AMB_ROOT/bin/ambitious" "$@" < /dev/null; }
while read -r u; do
  case "$u" in file\ *) url="file://$docs/${u#file }";; *) url="http://127.0.0.1:$port$u";; esac
  echo "== $u"
  amb text "$url" > "$work/text" 2> "$work/err"
  s=$?
  echo "$u: exit $s $(canon < "$work/err")" >> "$work/said"
  amb parse "$url" > "$work/tree" 2> /dev/null || { echo "no page"; continue; }
  if [ $s = 0 ]; then echo "title: $(head -1 "$work/text")"; else echo "title: $(sed -n -e 's|.*<title>\(.*\)</title>.*|\1|p' "$work/tree")"; fi
  sed '$d' "$work/tree" | sed '1s/^.*<html/<html/'
  echo "-- text"
  sed '1,3d' "$work/text"
  echo
done < "$AMB_ROOT/tests/integ/documents.list" | canon > "$work/ours"
if cmp -s "$AMB_ROOT/tests/pages/documents.chromium" "$work/ours"; then echo "the same $(grep -c '^== ' "$work/ours") documents as Chromium's"
else diff "$AMB_ROOT/tests/pages/documents.chromium" "$work/ours"; fi
echo "-- what ambitious text said, and how it ended, of what has no text:"
grep -v 'exit 0 $' "$work/said"
echo "-- an image's document asks for its image once:"
amb load "http://127.0.0.1:$port/image/png/wide.png" 2>&1 | canon
kill $pid
rm -rf "$work"
