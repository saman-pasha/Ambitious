"""aggr.py FILE.ll -- whole-object loads and stores of more than 64 scalars, by function"""
import re, collections, sys
t=open(sys.argv[1],errors='replace').read().split('\n'); types={}
for l in t:
    m=re.match(r'(%[^ ]+) = type (.*)$',l)
    if m: types[m.group(1)]=m.group(2)
memo={}
def count(ty):
    ty=ty.strip()
    if ty in memo: return memo[ty]
    if ty.startswith('%'):
        memo[ty]=1; r=count(types.get(ty,'i8')); memo[ty]=r; return r
    m=re.match(r'\[(\d+) x (.*)\]$',ty)
    if m: r=int(m.group(1))*count(m.group(2)); memo[ty]=r; return r
    if ty.startswith('{') or ty.startswith('<{'):
        s=ty.strip('<>').strip()[1:-1]; d=0; parts=[]; cur=''
        for ch in s:
            if ch in '[{<(': d+=1
            if ch in ']}>)': d-=1
            if ch==',' and d==0: parts.append(cur); cur=''
            else: cur+=ch
        if cur.strip(): parts.append(cur)
        r=sum(count(p) for p in parts); memo[ty]=r; return r
    return 1
fn=None; agg=collections.defaultdict(lambda: [0,0,set()])
for l in t:
    if l.startswith('define '): fn=re.search(r'@("[^"]+"|[^(]+)\(',l).group(1)
    m=re.match(r'\s+(?:%\S+ = load|store) (?:volatile )?(%[^ ,]+|\[[^,]*\]|\{.*?\})[ ,]',l)
    if m and not re.match(r'%[0-9a-z]',m.group(1)) or m and m.group(1).startswith(('%struct','%union','%"')):
        n=count(m.group(1))
        if n>64: a=agg[fn]; a[0]+=1; a[1]+=n; a[2].add(m.group(1)[:40])
for f,(a,b,k) in sorted(agg.items(),key=lambda x:-x[1][1])[:12]: print('   %6d scalars, %2d: %s  %s'%(b,a,f,' '.join(sorted(k))))
