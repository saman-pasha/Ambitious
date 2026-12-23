#!/bin/bash
# run.sh SHAPE N... -- compiled with -fsyntax-only and -c by the pinned compiler and by the cured copy, CPU seconds
S=/tmp/claude-0/s/892025117140/scratchpad; export AMB_ROOT=/home/user/Ambitious; . $AMB_ROOT/toolchain/env.sh; cd $S/f48b; TIMEFORMAT=%U; w=$1; shift
for n in "$@"; do python3 -I gen.py $w $n > $w$n.c; r="$w $n:"; for c in ~/Projects/GitHub/cicilang $S/cicilang-quick3; do t=$( { time nice -n 10 timeout 400 $c/bin/cicilang --no-kb -O1 -c $w$n.c -o $w$n.$(basename $c).o > $w$n.log 2>&1; } 2>&1 | tail -1 ); r="$r $t"; done; cmp -s $w$n.cicilang.o $w$n.cicilang-quick3.o && echo "$r same" || echo "$r DIFFERS $(head -c 200 $w$n.log)"; done
