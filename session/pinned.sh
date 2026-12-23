#!/bin/bash
# pinned.sh SRCROOT UNIT... -- each unit of the tree at SRCROOT compiled by the pinned cicilang: its CPU seconds
# (the objects go to fixobj/pin-*; the tree's own include/ is used)
S=/tmp/claude-0/s/892025117140/scratchpad; R=$1; shift; AMB_ROOT=$R; export AMB_ROOT; . /home/user/Ambitious/toolchain/env.sh
COCOLOG_LIBRARY="/home/user/Ambitious/prolog:$CICILANG/library"; export COCOLOG_LIBRARY
tag=$(basename $R)
for u in "$@"; do o=$S/fixobj/pin-$tag-$(echo $u | tr / -).o; rm -f $o
  t=$( { TIMEFORMAT='%U'; time timeout 1700 $AMB_CICILANG $AMB_CICILANG_FLAGS -c $R/src/$u.c -o $o < /dev/null > $o.log 2>&1; } 2>&1 | tail -1)
  echo "$tag $u: $t s cpu$( [ -s $o ] || echo ' NO OBJECT' ) $(head -1 $o.log | cut -c1-120)"
done
