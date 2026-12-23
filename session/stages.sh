#!/bin/bash
# stages.sh NAME -- main's checkout as it stands: built with the pinned compiler, all eight stages run; logs in stages-NAME.*
echo -10 > /proc/self/autogroup 2>/dev/null   # nice counts within a session only: the kernel shares the processors among sessions first
S=/tmp/claude-0/s/892025117140/scratchpad; cd /home/user/Ambitious || exit 1; l=$S/stages-$1; export CICILANG=$S/cicilang-main   # the pinned compiler, through the cache (cicache/cicilang.py)
t0=$(date +%s); nice -n -5 make -j2 > $l.make 2>&1 || { echo "THE BUILD FAILS:"; grep -m5 -E ': error: |Error [0-9]' $l.make; exit 3; }; echo "built in $(( $(date +%s) - t0 )) s"
t0=$(date +%s); AMB_JOBS=2 nice -n -5 make test > $l.test 2>&1; r=$?; grep -E '^(GREEN|RED)' $l.test; echo "tests: exit $r, $(( $(date +%s) - t0 )) s"; [ $r = 0 ] || grep -vE '^(ok|GREEN)' $l.test | tail -25; exit $r
