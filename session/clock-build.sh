#!/bin/bash
# builds my own tree w-clock from main's finished build and its changed sources, with the development compiler
S=/tmp/claude-0/s/892025117140/scratchpad; M=/home/user/Ambitious; cd $S/w-clock || exit 1
export CICILANG=$S/cicilang-fast
if [ ! -d build ]; then cp -a $M/build build; find build -name '*.d' -exec sed -i "s|$M/|$S/w-clock/|g" {} +; sleep 1; now=$(date '+%Y-%m-%d %H:%M:%S'); find build -type f -exec touch -d "$now" {} +; sleep 1; touch $(git diff --name-only); fi
make -n build/ambitious | grep -o -- '-c src/[a-z_/0-9]*\.c' | wc -l
t0=$(date +%s); nice -n 5 make -j2 > $S/clock.make 2>&1; r=$?; echo "make: exit $r, $(( $(date +%s) - t0 )) s"; [ $r = 0 ] || grep -m8 -E 'error|Error' $S/clock.make | cut -c1-300; exit $r
