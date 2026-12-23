import collections, sys
n=sys.argv[1]; k=int(sys.argv[2]) if len(sys.argv)>2 else 30
p=collections.Counter(); T=0; d=collections.defaultdict(collections.Counter)
for l in open('/tmp/claude-0/s/892025117140/scratchpad/prof/%s.pro'%n,errors='replace'):
    if l.startswith('total'): T=int(l.split()[1]); continue
    c,a,b=l.rstrip('\n').split('\t'); p[b]+=int(c); d[b][a]+=int(c)
print(T,'samples, %.0f s'%(T*0.004 if T else 0))
for x,c in p.most_common(k): print('%5.1f%% %-28s %s'%(100*c/T,x,'  '.join('%s %.1f'%(a,100*n/T) for a,n in d[x].most_common(5))))
