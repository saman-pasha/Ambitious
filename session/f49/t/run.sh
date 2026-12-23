#!/bin/bash
# run.sh COPY FILE.c -- built by COPY and by clang (own dropped) at -O0 and -O2, the outputs compared; the memset and memcpy calls counted
S=/tmp/claude-0/s/892025117140/scratchpad; export AMB_ROOT=/home/user/Ambitious; . $AMB_ROOT/toolchain/env.sh; cd $S/f49/t; f=$2; n=$(basename $1)-$(basename $f .c); TIMEFORMAT='%U s'
sed 's/\bown //g' $f > ref-$(basename $f); clang -w -O1 ref-$(basename $f) -o ref.out && ./ref.out > ref.txt 2> ref.err; [ -s ref.err ] && head -3 ref.err
for o in -O0 -O2; do time nice -n 5 $1/bin/cicilang --no-kb $o $f -o $n$o.out; valgrind -q --error-exitcode=9 ./$n$o.out > $n$o.txt 2> $n$o.err; echo "$o exit $?"; cmp -s ref.txt $n$o.txt && echo "same as clang's" || { echo DIFFERS; diff ref.txt $n$o.txt | head; }; head -3 $n$o.err; done
$1/bin/cicilang --no-kb -S -emit-llvm $f -o $n.ll; grep -c "call void @llvm.memcpy" $n.ll; grep -c "call void @llvm.memset" $n.ll; grep -cE "store (%struct|\[)" $n.ll
