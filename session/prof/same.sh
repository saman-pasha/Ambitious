#!/bin/bash
# same.sh COPY OUT -- every unit of main compiled by COPY, one after another at nice 10, its object beside main's own; js/intl waits for main's new object
S=/tmp/claude-0/s/892025117140/scratchpad; export AMB_ROOT=/home/user/Ambitious; . $AMB_ROOT/toolchain/env.sh; cd $AMB_ROOT; TIMEFORMAT=%U; d=$S/same-$(basename $1); mkdir -p $d; : > $2
for u in $(sed 's/:.*//' $S/fast-all.txt); do o=$d/$(echo $u | tr / -).o; t=$( { time nice -n 10 $1/bin/cicilang $AMB_CICILANG_FLAGS -c src/$u.c -o $o < /dev/null > $o.log 2>&1; } 2>&1 | tail -1); cmp -s $o build/obj/$u.o && r=same || r=DIFFERS; echo "$u $r $t s $(grep -c error $o.log)" >> $2; done; grep -c " same " $2; grep DIFFERS $2
