#!/bin/bash
# vg.sh PAGE... -- the browser itself renders each page under valgrind: every error and every kind of leak
S=/tmp/claude-0/s/892025117140/scratchpad; cd /home/user/Ambitious; AMB_ROOT=$PWD; export AMB_ROOT; . toolchain/env.sh
for p in "$@"; do s=$(date +%s); timeout 100 valgrind -q --leak-check=full --errors-for-leak-kinds=all --error-exitcode=9 build/ambitious render tests/pages/$p.html $S/vg/$p.png > $S/vg/$p.log 2>&1; r=$?
  echo "$p: exit $r, $(( $(date +%s) - s )) s $( [ $r = 9 ] && grep -m2 -E 'definitely|indirectly|possibly|reachable|Invalid|uninit' $S/vg/$p.log | cut -c1-140 | tr '\n' ';' )"; done
