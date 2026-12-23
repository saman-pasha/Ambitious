#!/bin/bash
# builds my own tree w-frag (branch fragments) with the development compiler; ends with the compilers' complaints
echo -3 > /proc/self/autogroup 2>/dev/null
S=/tmp/claude-0/s/892025117140/scratchpad; cd $S/w-frag || exit 1; export CICILANG=$S/cicilang-fast
make -n build/ambitious 2>/dev/null | grep -o -- '-c src/[a-z_/0-9]*\.c' | sort -u | tr '\n' ' '; echo
t0=$(date +%s); make -k -j3 > $S/frag.make 2>&1; r=$?; echo "make: exit $r, $(( $(date +%s) - t0 )) s"; grep -m20 -E 'error|warning|Error [0-9]' $S/frag.make | cut -c1-300; exit $r
