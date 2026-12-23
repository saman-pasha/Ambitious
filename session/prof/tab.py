#!/usr/bin/env python3
"""tab.py FILE.pro [N] -- the profile: by the goal that runs (a builtin's own name, or `-' for a clause's work, under the last predicate called), and by the pair"""
import sys, collections
f = sys.argv[1]; n = int(sys.argv[2]) if len(sys.argv) > 2 else 40; g = collections.Counter(); p = collections.Counter(); pair = collections.Counter(); T = 0
for l in open(f, errors='replace'):
    if l.startswith('total'): T = int(l.split()[1]); continue
    c, a, b = l.rstrip('\n').split('\t'); c = int(c); g[a if a != '-' else 'clause ' + b] += c; p[b] += c; pair[(a, b)] += c
print('samples', T)
w = [('%5.1f%% %s' % (100 * c / T, k)) for k, c in g.most_common(n)]; q = [('%5.1f%% %s under %s' % (100 * c / T, k[0], k[1])) for k, c in pair.most_common(n)]
for a, b in zip(w, q): print('%-52s %s' % (a, b))
