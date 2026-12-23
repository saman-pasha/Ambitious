#!/bin/sh
# tools/bench/text-references.sh [NAME...] -- Chromium's side of tests/integ/text, react and documents: into tests/pages,
#   NAME.chromium of the pages innertext*: the console (tools/bench/console.js);
#   react-app and react-hydrate: NAME.chromium the console and NAME.text the text as loaded, NAME.used.* after the
#     actions of tests/integ/react.actions (tools/bench/console-actions.js);
#   documents.chromium: what document it makes of each line of tests/integ/documents.list (tools/bench/documents.js);
#   follow-click.used.text: follow-click.html's text after the clicks of tests/integ/text.sh;
#   NAME.text of each page of tests/integ/text.list: its title, its address, an empty line and its body's innerText.
# All of them by default. A page's own directory is written file:///ROOT/. Review the diff before keeping it.
AMB_ROOT=$(cd "$(dirname "$0")/../.." && pwd)
pages=$AMB_ROOT/tests/pages
bench=$AMB_ROOT/tools/bench
unset http_proxy HTTP_PROXY https_proxy HTTPS_PROXY no_proxy NO_PROXY
root() { sed -e "s|file://$AMB_ROOT/|file:///ROOT/|"; }
eval "set -- $(cat "$AMB_ROOT/tests/integ/react.actions") -- $*"
acts=
while [ "$1" != -- ]; do acts="$acts '$1'"; shift; done
shift
for p in ${*:-innertext innertext-page innertext-boxes innertext-space innertext-drawn innertext-case innertext-set innertext-hostile react-app react-hydrate documents follow-click.used $(cat "$AMB_ROOT/tests/integ/text.list")}; do
  case $p in
    innertext*) node "$bench/console.js" "$pages/$p.html" > "$pages/$p.chromium";;
    react-*)
      node "$bench/console-actions.js" "$pages/$p.html" > "$pages/$p.chromium"
      node "$bench/console-actions.js" --text "$pages/$p.html" | root > "$pages/$p.text"
      eval "node '$bench/console-actions.js' '$pages/$p.html' $acts" > "$pages/$p.used.chromium"
      eval "node '$bench/console-actions.js' --text '$pages/$p.html' $acts" | root > "$pages/$p.used.text";;
    follow-click.used) node "$bench/console-actions.js" --text "$pages/follow-click.html" --click '#f' --click '#a' --click '#b' | root > "$pages/$p.text";;
    documents)
      work=$(mktemp -d "${TMPDIR:-/tmp}/amb-docs.XXXXXX")
      node "$AMB_ROOT/tests/net/docserve.js" "$pages/docs" > "$work/port" &
      pid=$!
      while [ ! -s "$work/port" ]; do sleep 0.1; done
      port=$(cat "$work/port")
      node "$bench/documents.js" $(sed -e "s|^/|http://127.0.0.1:$port/|" -e "s|^file |file://$pages/docs/|" "$AMB_ROOT/tests/integ/documents.list") |
        sed -e "s/:$port\b/:PORT/g" -e "s|file://$pages/docs/|file:///ROOT/docs/|g" > "$pages/documents.chromium"
      kill $pid
      rm -rf "$work";;
    *) node "$bench/console-actions.js" --text "$pages/$p.html" | root > "$pages/$p.text";;
  esac
  echo "wrote $p's"
done
