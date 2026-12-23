#!/bin/bash
# who.sh UNIT -- the macros for which cicilang walks the unit with the macros' bodies in place, by kind
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=${ROOT:-/home/user/Ambitious}; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; cd $AMB_ROOT; n=$(echo $1 | tr / -); mkdir -p $S/who
timeout 400 $S/cicilang-who/bin/cicilang $AMB_CICILANG_FLAGS -c src/$1.c -o $S/who/$n.o < /dev/null > $S/who/$n.log 2>&1; echo "$1: windows $(grep -ac WINDOW $S/who/$n.log), at $(grep -a WINDOW $S/who/$n.log | sort | uniq -c | sort -rn | head -5 | tr -s " " | tr "\n" ";"); questions $(grep -a DEFS $S/who/$n.log | tail -1); $(grep -a HOLDS $S/who/$n.log | sort -u | grep -v "\[\]" | head -5 | cut -c1-300 | tr "\n" ";")"
