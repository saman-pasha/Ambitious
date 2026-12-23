#!/bin/bash
# same52.sh COPY OUT -- each unit of treeG compiled by the compiler at COPY, one at a time at the lowest priority; its object against the one the pinned compiler made
S=/tmp/claude-0/s/892025117140/scratchpad; export AMB_ROOT=$S/treeG; . $AMB_ROOT/toolchain/env.sh; cd $AMB_ROOT || exit 1; TIMEFORMAT=%U; d=$S/f48b/same52; mkdir -p $d; : > $2
for s in $(ls -Sr $(find src -name '*.c' | grep -v '^src/script/idl')); do u=${s#src/}; u=${u%.c}; [ -f build/obj/$u.o ] || { echo "$u: no object" >> $2; continue; }
  t=$( { time nice -n 19 $1/bin/cicilang $AMB_CICILANG_FLAGS -c $s -o $d/o.o < /dev/null > $d/log 2>&1; } 2>&1 | tail -1 ); cmp -s $d/o.o build/obj/$u.o && r=same || r="DIFFERS $(head -c 160 $d/log)"; echo "$u $t $r" >> $2; done
echo "$(grep -c ' same$' $2) same, $(grep -c DIFFERS $2) differ, $(awk '{s+=$2} END {print s}' $2) s in all"
