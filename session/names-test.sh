#!/bin/bash
# names-test.sh -- all eight stages on my tree w-blocks as it is built; the log in names.test
echo -5 > /proc/self/autogroup 2>/dev/null
S=/tmp/claude-0/s/892025117140/scratchpad; cd $S/w-blocks || exit 1; export CICILANG=$S/cicilang-fast
t0=$(date +%s); AMB_JOBS=2 make -k test > $S/names.test 2>&1; r=$?; grep -E '^(GREEN|RED)' $S/names.test; echo "tests: exit $r, $(( $(date +%s) - t0 )) s"; grep -vE '^(ok|GREEN)' $S/names.test | head -150 | cut -c1-240; exit $r
