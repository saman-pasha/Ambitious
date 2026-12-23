import collections,sys
sys.path.insert(0,'/tmp/claude-0/s/892025117140/scratchpad/briefs/12bs'); sys.argv=['x']
import compare as c
by=collections.OrderedDict(); n=0; dead=[]; pp=collections.Counter()
for p,nc,na,ref,tak,wr,co,C,A in c.rows:
    if all(A[v][1]=='' for v in A): dead.append(p); continue
    for v in co: by.setdefault(v,[]).append((p,A[v][1],C[v][1])); n+=1; pp[p]+=1
print(len(dead),'properties with no computed value here:',' '.join(dead)); print(n,'pairs compute otherwise, of',len(by),'values')
l=sorted(by.items(),key=lambda x:-len(x[1]))
for v,ps in l[:int(sys.argv[1]) if len(sys.argv)>1 else 175]: print('%3d %s  <- %s'%(len(ps),v[:64],'; '.join('%s %s / %s'%(a,b[:44],d[:58]) for a,b,d in ps[:1]+ps[-1:])))
print(pp.most_common(90))
