#!/bin/bash
# safe.sh -- one safety copy of all unfinished work, pushed to GitHub: each worktree's commits and what is not committed there, and the
# session's briefs and scripts, as one commit on the branch below. It has an index of its own: nothing in a worktree is touched.
# Says one line; exit 0 pushed or nothing new, 1 a failure (tried again at the next turn), 3 the branch was deleted on GitHub (stop).
S=/tmp/claude-0/s/892025117140/scratchpad; M=/home/user/Ambitious; B=claude/lucid-keller-u34ns3; D=$S/safe; cd $M || exit 1
TRAILER="Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_014LqU6oyCmjAL8b2Q2nTMP6"
exec 9> "$D/lock"; flock -w 300 9 || { echo "safety copy: another one has been running for five minutes"; exit 1; }
now=$(date -u +'%Y-%m-%d %H:%M UTC'); last=$(cat $D/last 2>/dev/null)
remote=$(timeout 60 git ls-remote origin "refs/heads/$B" 2>/dev/null) || { echo "safety copy: GitHub did not answer"; exit 1; }
if [ -z "$remote" ] && [ -n "$last" ]; then echo "safety copy: the branch $B was deleted on GitHub: not made again"; exit 3; fi
parents=(); list=""; state=""
while read -r w; do
  [ -e "$w/.git" ] || continue
  if [ "$w" = "$M" ]; then       # main's own checkout: only what GitHub's main has not (a commit not pushed yet, a merge under test)
    n=main-checkout; p=main-not-pushed; rm -f "$D/index.$n"
    [ "$(git rev-parse HEAD)" = "$(git rev-parse origin/main)" ] && git diff --quiet HEAD && continue
  else n=$(basename "$w"); [ -f "$D/name.$n" ] && p=$(cat "$D/name.$n") || p=$n; fi
  h=$(git -C "$w" rev-parse HEAD) || continue; export GIT_INDEX_FILE=$D/index.$n
  [ -f "$GIT_INDEX_FILE" ] || git -C "$w" read-tree HEAD
  git -C "$w" add -u 2>/dev/null
  # new files, but none over 5 MB (a log, a picture, a core)
  git -C "$w" ls-files -o --exclude-standard -z | while IFS= read -r -d '' f; do [ -f "$w/$f" ] && [ "$(stat -c %s "$w/$f")" -le 5000000 ] && printf '%s\0' "$f"; done > "$D/new.$n"
  [ -s "$D/new.$n" ] && git -C "$w" --literal-pathspecs add --pathspec-from-file="$D/new.$n" --pathspec-file-nul 2>/dev/null
  t=$(git -C "$w" write-tree) || { echo "safety copy: $p could not be read"; unset GIT_INDEX_FILE; continue; }; unset GIT_INDEX_FILE
  if [ "$t" = "$(git rev-parse "$h^{tree}")" ]; then c=$h; what="its commits, nothing beside them"
  else c=$(git cat-file commit "$h" | sed -n 's/^committer .* \([0-9]* [+-][0-9]*\)$/\1/p' | head -1 | { read -r d; GIT_AUTHOR_DATE="$d" GIT_COMMITTER_DATE="$d" git commit-tree "$t" -p "$h" -m "Safety copy of $p: its work that is not committed yet" -m "$TRAILER"; }); what="its commits and what is not committed yet"; fi
  parents+=(-p "$c"); state="$state $p=$c"; list="$list
- $p: \`$c\` ($what; $(git rev-list --count origin/main.."$h") commits past main)"
done < <(git worktree list --porcelain | sed -n 's/^worktree //p')
# branches that no worktree has checked out, with commits that are neither on main nor in what is already listed
while read -r b h; do
  [ "$b" = main ] || git merge-base --is-ancestor "$h" origin/main && continue
  git worktree list --porcelain | grep -qx "branch refs/heads/$b" && continue
  parents+=(-p "$h"); state="$state $b=$h"; list="$list
- $b: \`$h\` (a branch kept aside; $(git rev-list --count origin/main.."$h") commits past main)"
done < <(git for-each-ref --format='%(refname:short) %(objectname)' refs/heads)
# the briefs and scripts: text, of the scratchpad's top and of the probes' folders
rm -rf $D/tree && mkdir -p $D/tree/session && cd $S && for f in *.md *.js *.sh *.py *.pl c159/*.js f45b/*.py f45b/*.sh f47/*.py f47/*.sh inv/gen.js inv/ask.js inv/missing.txt inv/claims.html inv/shadow.html briefs/* fetch/*.sh fetch/*.js fetch/*.py fetch/*.html fetch/react/r1?.html sec/*.py sec/*.html briefs/*/* *.patch prof/*.py prof/*.sh f48b/*.py f48b/*.sh f48b/large.txt f49/*.c f49/t/* pd/*.py pd/*.sh cicache/*.py; do [ -f "$f" ] && [ "$(stat -c %s "$f")" -le 300000 ] && mkdir -p "$D/tree/session/$(dirname "$f")" && sed -e '/^ *Co-Authored-By:/d' -e 's/[A-Za-z0-9._-]*@\(gmail\|yahoo\|hotmail\|outlook\|icloud\)\.com//g' "$f" > "$D/tree/session/$f"; done; cd $M
# the measurements: an archive a folder, made by pause/evidence.py (which leaves out what holds an address or a key)
[ -d $S/pause/evidence ] && mkdir -p $D/tree/session/evidence && cp $S/pause/evidence/*.tar.xz $D/tree/session/evidence/
sum=$(cd $D/tree && find . -type f -print0 | sort -z | xargs -0 sha1sum | sha1sum | cut -c1-40)
[ "$state $sum" = "$(cat $D/state 2>/dev/null)" ] && { echo "safety copy: nothing new since the last"; exit 0; }
cat > $D/tree/README.md <<EOT
# Safety copy of Ambitious's unfinished work

Made by a script every ten minutes while work is going on, so that a lost machine loses nothing. Finished work is on \`main\`;
nothing is developed here, and this branch can be deleted once its packages are on \`main\`.

As of $now, main at \`$(git rev-parse --short origin/main)\`:
$list

$([ -f $S/PAUSED.md ] && echo "**The work is paused** (at the user's word, 2026-12-23): \`session/PAUSED.md\` says where each package stopped, what is known to be wrong, and what comes next." && echo)
To take one up again: \`git fetch origin $B\`, then \`git worktree add -b NAME ../NAME HASH\`.
The packages' briefs and the scripts they use are in \`session/\`.
EOT
t=$(GIT_INDEX_FILE=$D/index.tree sh -c "rm -f $D/index.tree; git --work-tree=$D/tree add -A -f . && git write-tree") || { echo "safety copy: the scripts could not be read"; exit 1; }
c=$({ echo "Safety copy, $now"; echo "$list"; echo; echo "$TRAILER"; } | git commit-tree "$t" ${last:+-p "$last"} "${parents[@]}") || { echo "safety copy: no commit"; exit 1; }
[ -n "$DRY" ] && { echo "$c"; exit 0; }
for i in 1 2 3 4; do timeout 120 git push -q origin "$c:refs/heads/$B" 2> $D/push.err && { echo "$c" > $D/last; echo "$state $sum" > $D/state; echo "safety copy pushed, $now:$(echo "$state" | sed -E 's/=([0-9a-f]{7})[0-9a-f]*/ \1/g')"; exit 0; }; sleep $((i * 2)); done
echo "safety copy: the push failed: $(head -c 200 $D/push.err)"; exit 1
