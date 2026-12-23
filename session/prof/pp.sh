#!/bin/bash
# pp.sh COPY FILE.c -- one unit of main's sources compiled by the cicilang at COPY under the profiling cocolog; its table is in prof/NAME.pro
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; cd $AMB_ROOT; n=$(basename $2 .c); rm -f $S/prof/$n.pro
export COCOLOG=$S/prof/coco/home PROF_OUT=$S/prof/$n.pro; TIMEFORMAT='%U s'; time nice -n 10 $1/bin/cicilang $AMB_CICILANG_FLAGS -c $2 -o $S/prof/$n.p.o < /dev/null > $S/prof/$n.p.log 2>&1; echo "exit $?"; head -c 300 $S/prof/$n.p.log
