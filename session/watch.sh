#!/bin/bash
# watch.sh -- a safety copy of the unfinished work every ten minutes (safe.sh), and the end of this script when a package's branch has a
# READY commit not seen before (one line for each). It also ends, and says why, when the copies stop working, and after 115 minutes.
S=/tmp/claude-0/s/892025117140/scratchpad; cd /home/user/Ambitious; bad=0; t0=$(date +%s); next=0
while :; do
  now=$(date +%s)
  if [ $now -ge $next ]; then
    r=$($S/safe.sh 2>&1); e=$?; echo "$(date -u +%H:%M) $r" >> $S/safe/log; next=$((now + 600))
    [ $e = 3 ] && { echo "$r"; exit 3; }
    if [ $e = 0 ]; then bad=0; else bad=$((bad + 1)); next=$((now + 120)); fi
    [ $bad -ge 5 ] && { echo "the safety copy has failed five times: $r"; exit 1; }
  fi
  n=0
  for b in $(git for-each-ref --format='%(refname:short)' 'refs/heads/worktree-wf_*'); do
    while read -r h t; do
      [ -n "$h" ] || continue; grep -q "$h" $S/ready.seen && continue
      echo "$h" >> $S/ready.seen; echo "$b: $h $t"; n=$((n + 1))
    done < <(git log --format='%H %s' --grep='^READY: ' main.."$b" 2>/dev/null)
  done
  [ $n -gt 0 ] && { $S/safe.sh >> $S/safe/log 2>&1; exit 0; }
  [ $((now - t0)) -gt 6900 ] && { echo "no READY commit in 115 minutes; the last copy: $(tail -1 $S/safe/log)"; exit 0; }
  sleep 5
done
