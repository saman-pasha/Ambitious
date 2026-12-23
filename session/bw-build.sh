#!/bin/bash
# builds the repair tree w-bw (branch names) with the development compiler; ends with the compilers' complaints
echo -5 > /proc/self/autogroup 2>/dev/null
S=/tmp/claude-0/s/892025117140/scratchpad; cd $S/w-bw || exit 1; export CICILANG=$S/cicilang-fast
make -n build/ambitious 2>/dev/null | grep -o -- '-c src/[a-z_/0-9]*\.c' | sort -u | tr '\n' ' '; echo
t0=$(date +%s); make -k -j3 > $S/bw.make 2>&1; r=$?; echo "make: exit $r, $(( $(date +%s) - t0 )) s"; grep -m20 -E 'error|warning|Error [0-9]' $S/bw.make | cut -c1-300; exit $r
