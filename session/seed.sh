#!/bin/sh
# seed.sh -- run at the root of a fresh worktree of Ambitious: main's finished build copied in, its times made new, so that
# make rebuilds only what the worktree changes. The commit must be the one the build was made from.
M=/home/user/Ambitious
[ -f Makefile ] && [ -f contracts/dom.pl ] || { echo "seed.sh: not the root of a checkout of Ambitious" >&2; exit 1; }
here=$(pwd)
[ "$here" = "$M" ] && { echo "seed.sh: this is main itself" >&2; exit 1; }
[ -d build ] && { echo "seed.sh: build/ is here already" >&2; exit 1; }
want=$(cat "$M/build/SEED") || { echo "seed.sh: main has no finished build to copy" >&2; exit 1; }
git diff --quiet "$want" -- src contracts include prolog Makefile || { echo "seed.sh: the sources differ from $want, which the build is of: run make -j2 instead" >&2; exit 1; }
cp -a "$M/build" build || exit 1
# the units' dependencies name the checkout they were compiled in
find build -name '*.d' -exec sed -i "s|$M/|$here/|g" {} +
# one time for all, later than every source: an object is never older than its .d
sleep 1; now=$(date '+%Y-%m-%d %H:%M:%S'); find build -type f -exec touch -d "$now" {} +
make -q build/ambitious && echo "seeded: build/ is current with $want" || { echo "seed.sh: make would rebuild:" >&2; make -n build/ambitious | grep -o -- '-c src/[a-z_/0-9]*\.c' >&2; exit 1; }
