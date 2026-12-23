#!/bin/sh
# cmp.sh UNIT...: each unit's user CPU seconds under cicilang 0.301 (the sources at a0253e4) and 1.6.195 (the working tree's)
S=/tmp/claude-0/s/892025117140/scratchpad
for u in "$@"; do
  a=$( AMB_ROOT=$S/oldamb; export AMB_ROOT; . $S/oldamb/toolchain/env.sh; cd $S/oldamb; COCOLOG_LIBRARY=$S/oldamb/prolog:$S/cicilang-0301/library; export COCOLOG_LIBRARY
       bash -c "TIMEFORMAT='%U'; time nice $S/cicilang-0301/bin/cicilang $AMB_CICILANG_FLAGS -c src/$u.c -o $S/time/o_$(echo $u | tr / _).o > /dev/null 2> $S/time/o.err" 2>&1 | tail -1 )
  b=$( AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; cd $AMB_ROOT
       bash -c "TIMEFORMAT='%U'; time nice $AMB_CICILANG $AMB_CICILANG_FLAGS -c src/$u.c -o $S/time/n_$(echo $u | tr / _).o > /dev/null 2> $S/time/n.err" 2>&1 | tail -1 )
  echo "$u: 0.301 $a s, 1.6.195 $b s"
done
