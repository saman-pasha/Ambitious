# rt.sh TOP OUT [CICILANG] -- the whole run's self time by predicate
AMB_ROOT=/home/user/Ambitious; export AMB_ROOT; . $AMB_ROOT/toolchain/env.sh
COCOLOG_LIBRARY=${3:-/root/Projects/GitHub/cicilang}/library:$COCOLOG_LIBRARY; export COCOLOG_LIBRARY
cd /tmp/claude-0/s/892025117140/scratchpad/prof
/root/Projects/GitHub/cocolog/cocolog --local query "use_module(library(flow/debug)), flow_run_time(cp_goal, [source('$1'), timeout(900000)], RT), flow_run_time_text(RT, T), open('$2', write, F), write(F, T), close(F)" < /dev/null > /tmp/claude-0/s/892025117140/scratchpad/prof/rt-$(basename $1 .pl).txt 2>&1
echo "exit $?" >> /tmp/claude-0/s/892025117140/scratchpad/prof/rt-$(basename $1 .pl).txt
