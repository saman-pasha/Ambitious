#!/bin/bash
# aggr.sh COPY -- each unit's LLVM code by COPY, one unit after another at nice 10; the time of it, and the whole-object copies in it
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; cd $AMB_ROOT; TIMEFORMAT=%U
for u in $(sed 's/:.*//' $S/fast-all.txt); do n=$(echo $u | tr / -); t=$( { time nice -n 10 $1/bin/cicilang $AMB_CICILANG_FLAGS -S -emit-llvm src/$u.c -o $S/ll/$n.ll < /dev/null > $S/ll/$n.log 2>&1; } 2>&1 | tail -1); echo "$u $t s"; python3 -I $S/prof/aggr.py $S/ll/$n.ll; done
