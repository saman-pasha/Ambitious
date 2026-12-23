#!/bin/bash
# run.sh COPY FILE.c [flags] -- one unit of main's sources compiled by the instrumented copy, its table
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=${ROOT:-/home/user/Ambitious}; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; cd $AMB_ROOT; c=$1; f=$2; shift 2; n=$(basename $f .c)
nice -n 10 $c/bin/cicilang $AMB_CICILANG_FLAGS "$@" -c $f -o $S/prof/$n.o < /dev/null > $S/prof/$n.log 2>&1; echo "$f: exit $?"; grep -a PROF $S/prof/$n.log | sed 's/.*PROF //' | head -${TOP:-40}; grep -av PROF $S/prof/$n.log | head -5
