#!/bin/bash
# samprun.sh COPY FILE.c DELAY SECONDS -- compiles the unit with COPY and samples the compiler's process from DELAY seconds on, for SECONDS
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; cd $AMB_ROOT; n=$(basename $2 .c)
nice -n 10 $1/bin/cicilang $AMB_CICILANG_FLAGS -c $2 -o $S/prof/$n.s.o < /dev/null > $S/prof/$n.s.log 2>&1 & w=$!
sleep $3; p=$(ps -eo pid,ppid,args | awk -v w=$w '$2==w && /cocolog --local/{print $1}' | head -1); [ -n "$p" ] || p=$w; [ -n "$p" ] || { echo "no process"; exit 1; }
readlink /proc/$p/exe; nm ~/Projects/GitHub/cocolog/cocolog | $S/prof/samp $p 250 $4; wait $w; echo "exit $?"
