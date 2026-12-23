#!/bin/bash
# merge.sh COMMIT -- a package's READY commit brought into main's checkout, not committed: merged, built with the pinned compiler, all eight
# stages run. Ends with what happened; settle conflicts or a RED stage by hand, then commit (git commit -F), push, and write build/SEED.
echo -10 > /proc/self/autogroup 2>/dev/null   # nice counts within a session only: the kernel shares the processors among sessions first
S=/tmp/claude-0/s/892025117140/scratchpad; cd /home/user/Ambitious || exit 1; c=$1; l=$S/merge-$(git rev-parse --short $c); export CICILANG=$S/cicilang-main   # the pinned compiler, through the cache (cicache/cicilang.py)
[ -z "$(git status --porcelain | grep -v '^??')" ] || { echo "main's checkout has changes: nothing done"; exit 1; }
echo "main $(git rev-parse --short HEAD), $(git rev-list --count HEAD..$c) commits to bring, $(git rev-list --count $c..HEAD) of main's not in it"
git merge --no-ff --no-commit $c > $l.git 2>&1 || { echo "CONFLICTS:"; git diff --name-only --diff-filter=U; exit 2; }
[ "$(git write-tree)" = "$(git rev-parse $c^{tree})" ] && echo "main's tree is now the package's own, as it was tested" || echo "the merge is a tree of its own"
git diff --cached --stat HEAD | tail -1
t0=$(date +%s); nice -n -5 make -j2 > $l.make 2>&1 || { echo "THE BUILD FAILS:"; grep -m5 -E ': error: |Error [0-9]' $l.make; exit 3; }; echo "built in $(( $(date +%s) - t0 )) s"
t0=$(date +%s); AMB_JOBS=2 nice -n -5 make test > $l.test 2>&1; r=$?; grep -E '^(GREEN|RED)' $l.test; echo "tests: exit $r, $(( $(date +%s) - t0 )) s"; [ $r = 0 ] || grep -vE '^(ok|GREEN)' $l.test | tail -25; exit $r
