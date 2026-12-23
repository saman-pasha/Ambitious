#!/bin/bash
# build-cocolog.sh -- cocolog-next built as toolchain/bootstrap.sh builds cocolog
S=/tmp/claude-0/s/892025117140/scratchpad; AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; COCOLOG=$S/cocolog-next; export COCOLOG; . $AMB_ROOT/toolchain/env.sh
cd $COCOLOG; export PATH="$COCOLOG/tools/cc:$PATH" ZIGURATIP ZIGURATIP_HOME CICILI
t() { s=$(date +%s); "$@" > $S/cocolog-next-$2.log 2>&1; r=$?; echo "make $2: exit $r, $(( $(date +%s) - s )) s"; }
t make cocolog; t make client; t make schema; t make modules
./cocolog --version; ./cocolog query "X is 6*7, write(X), nl"
