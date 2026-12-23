#!/bin/bash
# pair.sh A B UNIT... -- each unit compiled by the compilers A and B at the same time (one load for both); CPU seconds and the objects against main's
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; cd $AMB_ROOT; a=$1; b=$2; shift 2; mkdir -p $S/prof/pair; TIMEFORMAT=%U
one() { local n=$(echo $2 | tr / -) t; t=$( { time nice -n 10 $1/bin/cicilang $AMB_CICILANG_FLAGS -c src/$2.c -o $S/prof/pair/$n.$3.o < /dev/null > $S/prof/pair/$n.$3.log 2>&1; } 2>&1 | tail -1); cmp -s $S/prof/pair/$n.$3.o build/obj/$2.o && c=same || c=DIFFERS; echo "$3 $t $c" > $S/prof/pair/$n.$3.t; }
for u in "$@"; do n=$(echo $u | tr / -); one $a $u a & one $b $u b & wait; read _ ta ca < $S/prof/pair/$n.a.t; read _ tb cb < $S/prof/pair/$n.b.t; echo "$u: $ta s $ca, $tb s $cb, $(python3 -c "print('%.2f times' % ($ta / $tb))")"; done
