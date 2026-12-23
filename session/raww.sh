#!/bin/bash
# raww.sh UNIT -- which of cicilang's two roads into the slow walk a unit takes: its macros by kind, and the lexer's words of its own literals
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=${ROOT:-/home/user/Ambitious}; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; cd $AMB_ROOT; n=$(echo $1 | tr / -); mkdir -p $S/who
timeout ${T:-600} $S/cicilang-who/bin/cicilang $AMB_CICILANG_FLAGS -fsyntax-only src/$1.c < /dev/null > $S/who/$n.syn 2>&1
echo "$1: $(grep -a 'RAWWORDS\|HOLDS\|STMT\|SIZEOF' $S/who/$n.syn | grep -v ' \[\]$' | sed 's/dbg: note: //' | sort -u | cut -c1-400 | tr '\n' ';') questions $(grep -a DEFS $S/who/$n.syn | tail -1 | cut -c1-60)"
