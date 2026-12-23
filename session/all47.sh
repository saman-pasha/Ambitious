#!/bin/bash
# all47.sh UNIT -- the unit of a frozen copy of main's sources, compiled by the cured compiler, against main's object
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; mkdir -p $S/fixobj47; u=$1; o=$S/fixobj47/$(echo $u | tr / -).o
cd $AMB_ROOT; t=$( { TIMEFORMAT='%U'; time nice -n 10 $S/cicilang-47/bin/cicilang $AMB_CICILANG_FLAGS -c src/$u.c -o $o < /dev/null > $o.log 2>&1; } 2>&1 | tail -1)
cmp -s $o $S/obj-main/$u.o && c=identical || c=DIFFERS; echo "$u: $t s, $c $(head -c 100 $o.log)"
