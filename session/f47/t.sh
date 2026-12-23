#!/bin/bash
# t.sh KIND N -- CPU seconds of -c on the reduction: pinned, cured
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; cd $S/f47
python3 $1.py $2 > $1-$2.c; TIMEFORMAT=%U
a=$( { time ~/Projects/GitHub/cicilang/bin/cicilang --no-kb -O2 --target=x86_64-linux-gnu -c $1-$2.c -o $1-$2.a.o < /dev/null > $1-$2.a.log 2>&1; } 2>&1 )
b=$( { time $S/cicilang-47/bin/cicilang --no-kb -O2 --target=x86_64-linux-gnu -c $1-$2.c -o $1-$2.b.o < /dev/null > $1-$2.b.log 2>&1; } 2>&1 )
cmp -s $1-$2.a.o $1-$2.b.o && c="identical objects" || c="OBJECTS DIFFER"; echo "$1 $2: $a s, cured $b s, $c $(head -c 100 $1-$2.a.log)"
