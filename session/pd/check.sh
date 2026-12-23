#!/bin/bash
# check.sh -- the new tool's lines beside the old one's: each page's drawing with its screenshot, and one page's screenshot with the next's
S=/tmp/claude-0/s/892025117140/scratchpad; cd /home/user/Ambitious/tests/pages; n=0; bad=0; prev=bullets
for s in *.shot.png; do p=${s%.shot.png}; for a in ../golden/render/$p.png $prev.shot.png; do [ -e $a ] || continue
  python3 -I $S/pd/old.py $a $s $p.regions > $S/pd/o 2>&1; python3 -I $S/pd/new.py $a $s $p.regions > $S/pd/n 2>&1; n=$((n + 1)); cmp -s $S/pd/o $S/pd/n || { bad=$((bad + 1)); echo "DIFFERS: $a $s"; }; done; prev=$p; done
echo "$n comparisons, $bad differ"
