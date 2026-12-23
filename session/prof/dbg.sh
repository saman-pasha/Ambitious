#!/bin/bash
# dbg.sh UNIT -- compiles src/UNIT.c with the instrumented cicilang: the time that nb_setval/2 takes, by key
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh
COCOLOG_LIBRARY=$S/cicilang-dbg/library:$COCOLOG_LIBRARY; export COCOLOG_LIBRARY; n=$(echo $1 | tr / -)
s=$(date +%s); timeout 900 $AMB_COCOLOG --local query "use_module(library(cicilang)), ccl_drive(['$AMB_ROOT/src/$1.c'], [target('x86_64-linux-gnu'), include('$AMB_ROOT/include'), compile_only, out('$S/prof/dbg-$n.o'), opt('-O2')]), dbg_report" < /dev/null > $S/prof/dbg-$n.txt 2>&1
echo "$1: exit $?, $(( $(date +%s) - s )) s"; tail -16 $S/prof/dbg-$n.txt | cut -c1-200
