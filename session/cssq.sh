#!/bin/bash
# cssq.sh PAGE... -- each page's computed values asked for in two queries and in one: the verdicts and the times
S=/tmp/claude-0/s/892025117140/scratchpad; cd $S/treeG; W=$S/cssq
for n in "$@"; do p=tests/pages/$n; export AMB_WORK=$W/$n; mkdir -p $AMB_WORK; set --; [ -e $p.hover ] && set -- --hover "$(cat $p.hover)"
t0=$(date +%s%N); sh bin/ambitious "$@" query $p.html "dom_attr(N, id, I), dom_attr(N, 'data-check', _), css_computed(N, P, V, _)" > $W/$n.a1 2>&1; sh bin/ambitious "$@" query $p.html "dom_attr(N, id, I), dom_attr(N, 'data-check', _), css_custom(N, P, V)" >> $W/$n.a1 2>&1
t1=$(date +%s%N); sh bin/ambitious "$@" query $p.html "dom_attr(N, id, I), dom_attr(N, 'data-check', _), ( css_computed(N, P, V, _) ; css_custom(N, P, V) )" > $W/$n.a2 2>&1; t2=$(date +%s%N)
python3 -I tools/cssref.py $W/$n.a1 $p.chromium > $W/$n.r1; python3 -I tools/cssref.py $W/$n.a2 $p.chromium > $W/$n.r2
echo "$n: $(cmp $W/$n.r1 $W/$n.r2 && echo same) $(tail -1 $W/$n.r2) | two $(( (t1-t0)/1000000 )) ms, one $(( (t2-t1)/1000000 )) ms"; done
