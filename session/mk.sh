#!/bin/bash
# mk.sh UNIT... -- each unit built by make in /home/user/Ambitious with the pinned compiler, one after another, its CPU seconds printed, and its object held to the one before (keepobj)
S=/tmp/claude-0/s/892025117140/scratchpad; cd /home/user/Ambitious; TIMEFORMAT=%U
for u in "$@"; do t=$( { time make build/obj/$u.o > $S/mk-$(echo $u | tr / -).log 2>&1; } 2>&1 | tail -1); cmp -s build/obj/$u.o $S/keepobj/obj/$u.o && c=identical || c=DIFFERS; echo "$u: $t s, $c"; done
