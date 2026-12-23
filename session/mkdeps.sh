#!/bin/sh
# mkdeps.sh -- the .d of every object already built, by the preprocessor alone, dated as its source (older than the object)
cd /home/user/Ambitious; AMB_ROOT=$PWD; export AMB_ROOT; . toolchain/env.sh
one() { u=$1; $AMB_CICILANG $AMB_CICILANG_FLAGS -MM -MP -MT build/obj/$u.o src/$u.c > build/obj/$u.d.new 2> /dev/null < /dev/null && mv build/obj/$u.d.new build/obj/$u.d && touch -r src/$u.c build/obj/$u.d || echo "no .d for $u"; }
if [ $# -ge 1 ]; then for u in "$@"; do one $u; done; exit; fi
find build/obj -name '*.o' | sed 's|^build/obj/||; s|\.o$||' | xargs -P 3 -n 6 sh $0
