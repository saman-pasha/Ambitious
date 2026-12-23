#!/bin/bash
# timed.sh UNIT... -- each unit made by the Makefile, its CPU seconds
cd /home/user/Ambitious
for u in "$@"; do t=$( { TIMEFORMAT='%U'; time make build/obj/$u.o > /dev/null 2>/tmp/claude-0/s/892025117140/scratchpad/timed.err; } 2>&1 | tail -1); echo "$u: $t s cpu"; done
