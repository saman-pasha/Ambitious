import collections,sys
sys.path.insert(0,'/tmp/claude-0/s/892025117140/scratchpad/briefs/12bs')
import compare as c
short=set()
by=collections.OrderedDict()
for p,nc,na,ref,tak,wr,co,C,A in c.rows:
    for v in ref: by.setdefault(v,[]).append(p)
l=sorted(by.items(),key=lambda x:-len(x[1]))
print(len(l),'values refused somewhere')
for v,ps in l[:230]: print('%3d %s  <- %s'%(len(ps),v[:70],' '.join(ps[:4])))
