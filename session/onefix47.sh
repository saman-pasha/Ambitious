#!/bin/bash
# onefix.sh UNIT... -- each unit compiled by the patched copy of cicilang, its CPU seconds, and whether its object is the build's
S=/tmp/claude-0/s/892025117140/scratchpad; cd /home/user/Ambitious; AMB_ROOT=$PWD; export AMB_ROOT; . toolchain/env.sh; mkdir -p $S/fixobj47
for u in "$@"; do o=$S/fixobj47/$(echo $u | tr / -).o
  t=$( { TIMEFORMAT='%U'; time $S/cicilang-47/bin/cicilang $AMB_CICILANG_FLAGS -c src/$u.c -o $o < /dev/null > $o.log 2>&1; } 2>&1 | tail -1)
  if [ -s $o.log ]; then w="says: $(head -1 $o.log | cut -c1-120)"; else w=''; fi
  if [ ! -f build/obj/$u.o ] || [ src/$u.c -nt build/obj/$u.o ]; then c='(no current object to compare)'; elif cmp -s $o build/obj/$u.o; then c='identical object'; else c='OBJECT DIFFERS'; fi
  echo "$u: $t s cpu, $c $w"
done
