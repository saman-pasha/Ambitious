#!/bin/bash
# ready.sh -- ends when a package's branch has a READY commit not seen before (one line for each), or when it has waited 115 minutes
S=/tmp/claude-0/s/892025117140/scratchpad; cd /home/user/Ambitious
for i in $(seq 1 1380); do
  n=0
  for b in $(git for-each-ref --format='%(refname:short)' 'refs/heads/worktree-wf_*'); do
    while read -r h t; do
      [ -n "$h" ] || continue; grep -q "$h" $S/ready.seen && continue
      echo "$h" >> $S/ready.seen; echo "$b: $h $t"; n=$((n + 1))
    done < <(git log --format='%H %s' --grep='^READY: ' main.."$b" 2>/dev/null)
  done
  [ $n -gt 0 ] && exit 0
  sleep 5
done
echo "no READY commit in 115 minutes"
