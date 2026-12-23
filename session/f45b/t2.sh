#!/bin/bash
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; cd $S/f45b; n=$1; python3 repro2.py $n > b$n.c; TIMEFORMAT=%U
a=$( { time timeout 100 ~/Projects/GitHub/cicilang/bin/cicilang --no-kb -fsyntax-only b$n.c < /dev/null > b$n.a.log 2>&1; } 2>&1 )
b=$( { time timeout 100 $S/cicilang-fast/bin/cicilang --no-kb -fsyntax-only b$n.c < /dev/null > b$n.b.log 2>&1; } 2>&1 )
echo "$n functions, $(wc -l < b$n.c) lines: $a s, cured $b s $(head -c 200 b$n.a.log)"
