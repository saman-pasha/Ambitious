#!/bin/bash
# pair.sh UNIT -- the unit compiled by the pinned compiler and by the cured one, at the same time: CPU seconds of each
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; cd $AMB_ROOT; u=$1; n=$(echo $u | tr / -); mkdir -p $S/pair
one() { { TIMEFORMAT='%U %R'; time $1/bin/cicilang $AMB_CICILANG_FLAGS -c src/$u.c -o $S/pair/$n.$2.o < /dev/null > $S/pair/$n.$2.log 2>&1; } 2>&1 | tail -1 > $S/pair/$n.$2.t; }
one ~/Projects/GitHub/cicilang a & one $S/cicilang-47 b & wait
cmp -s $S/pair/$n.a.o $S/pair/$n.b.o && c=identical || c=DIFFER; echo "$u: pinned $(cat $S/pair/$n.a.t), cured $(cat $S/pair/$n.b.t) (cpu, wall), $c"
