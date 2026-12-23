#!/bin/bash
# holds.sh UNIT... -- which macros make cicilang walk each unit whole (the instrumented copy)
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh; COCOLOG_LIBRARY=$S/cicilang-dbg/library:$COCOLOG_LIBRARY; export COCOLOG_LIBRARY
for u in "$@"; do n=$(echo $u | tr / -)
  /root/Projects/GitHub/cocolog/cocolog --local query "use_module(library(cicilang)), ccl_drive(['$AMB_ROOT/src/$u.c'], [target('x86_64-linux-gnu'), include('$AMB_ROOT/include'), compile_only, out('$S/fixobj/dbg-$n.o'), opt('-O2')])" < /dev/null > $S/fixobj/dbg-$n.txt 2>&1
  echo "$u: $(grep -c '^WINDOW' $S/fixobj/dbg-$n.txt) windows; $(grep '^HOLDS' $S/fixobj/dbg-$n.txt | sed 's|HOLDS [^ ]* ||' | cut -c1-300 | tr '\n' ' ')"
done
