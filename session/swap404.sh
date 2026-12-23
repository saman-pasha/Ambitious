#!/bin/bash
# swap404.sh -- the checkout of cocolog moved to 4.0.4 with the outputs built in the private copy, each put in place by a
# rename, so that a process that starts meanwhile finds a whole file, the old one or the new one
set -eu
S=/tmp/claude-0/s/892025117140/scratchpad; N=$S/cocolog-next; C=$HOME/Projects/GitHub/cocolog
[ -z "$(git -C $C status --short)" ] || { echo "the checkout has changes: stop"; exit 1; }
[ "$(git -C $N rev-parse HEAD)" = "$(git -C $C rev-parse origin/master)" ] || { echo "the copy is not at the head"; exit 1; }
# the outputs first (the sources that changed are not read by a run), then the sources by git
n=0
while IFS= read -r f; do
  [ -L "$N/$f" ] && continue                      # links into ZiguratIP's checkout: the same ones
  [ -f "$C/$f" ] && cmp -s "$N/$f" "$C/$f" && { touch -r "$N/$f" "$C/$f"; continue; }
  mkdir -p "$C/$(dirname "$f")"; cp -p "$N/$f" "$C/$f.next404"; mv -f "$C/$f.next404" "$C/$f"; n=$((n + 1)); echo "  $f"
done < <(cd $N && git ls-files --others --ignored --exclude-standard)
git -C $C merge -q --ff-only origin/master
# the sources that git wrote are older than what was built of them, for make
find $C -newer $N/cocolog -name '*.cicili' -not -path '*/.git/*' -exec touch -r $N/cocolog.cicili {} +
echo "$n outputs replaced; $(git -C $C log -1 --format='%h %s'); $(git -C $C status --short | wc -l) changes"
$C/cocolog --version
