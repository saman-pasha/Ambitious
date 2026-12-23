# compares the two sweeps: what Chromium accepts and this browser refuses, what it takes that Chromium refuses, and computed texts that differ
import sys,collections
D=sys.argv[1] if len(sys.argv)>1 else '/tmp/claude-0/s/892025117140/scratchpad/briefs/12bs/'
def load(f,cut=None):
    m=collections.OrderedDict()
    for l in open(f,errors='replace'):
        if cut:
            if not l.startswith('console log'): continue
            l=l.split('] ',1)[1]
        a=l.rstrip('\n').split(' | ')
        if len(a)!=4: a=(a+['','',''])[:4] if len(a)<4 else a[:2]+[' | '.join(a[2:-1]),a[-1]]
        m[(a[0],a[1])]=(a[2],a[3])
    return m
C=load(D+'values.chromium'); A=load(D+'values.raw',1)
props=[]; 
for k in list(C)+list(A):
    if k[0] not in props: props.append(k[0])
rows=[]
for p in props:
    c={k[1]:v for k,v in C.items() if k[0]==p}; a={k[1]:v for k,v in A.items() if k[0]==p}
    refused=[v for v in c if v not in a]; taken=[v for v in a if v not in c]; both=[v for v in c if v in a]
    written=[v for v in both if c[v][0]!=a[v][0]]; comp=[v for v in both if c[v][1]!=a[v][1]]
    rows.append((p,len(c),len(a),refused,taken,written,comp,c,a))
if __name__=='__main__':
    print('pairs: Chromium %d, here %d; refused here %d, taken here only %d, written otherwise %d, computed otherwise %d'%(len(C),len(A),sum(len(r[3]) for r in rows),sum(len(r[4]) for r in rows),sum(len(r[5]) for r in rows),sum(len(r[6]) for r in rows)))
    print('%-32s %6s %6s %7s %6s %7s %8s'%('property','C','here','refused','taken','written','computed'))
    for r in rows: print('%-32s %6d %6d %7d %6d %7d %8d'%(r[0],r[1],r[2],len(r[3]),len(r[4]),len(r[5]),len(r[6])))
