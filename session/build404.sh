#!/bin/bash
# build404.sh -- Ambitious built from nothing with cocolog 4.0.4, in a worktree of its own; then its objects against main's
S=/tmp/claude-0/s/892025117140/scratchpad; export COCOLOG=$S/cocolog-next; cd $S/tree404; s=$(date +%s)
nice -n 5 make -j3 > $S/build404.log 2>&1; echo "make: exit $?, $(( $(date +%s) - s )) s"; grep -ciE "warning" $S/build404.log
n=0; d=0; for o in $(cd /home/user/Ambitious/build/obj && find . -name '*.o'); do n=$((n+1)); cmp -s /home/user/Ambitious/build/obj/$o build/obj/$o || { d=$((d+1)); echo "differs: $o"; }; done; echo "$n objects, $d differ"
cmp /home/user/Ambitious/build/ambitious build/ambitious && echo "the same binary"
