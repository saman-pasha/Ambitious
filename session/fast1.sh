#!/bin/bash
# fast1.sh UNIT -- the unit compiled by the pinned compiler with both cures (findings 45 and 47), against main's object
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/tmp/claude-0/s/892025117140/scratchpad/treeF; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; mkdir -p $S/fastobj; u=$1; o=$S/fastobj/$(echo $u | tr / -).o
cd $AMB_ROOT; t=$( { TIMEFORMAT='%U'; time nice -n 10 $S/cicilang-fast/bin/cicilang $AMB_CICILANG_FLAGS -c src/$u.c -o $o < /dev/null > $o.log 2>&1; } 2>&1 | tail -1)
cmp -s $o /tmp/claude-0/s/892025117140/scratchpad/keepobj/obj/$u.o && c=identical || c=DIFFERS; echo "$u: $t s, $c $(head -c 100 $o.log)"
