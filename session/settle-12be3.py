import sys; sys.path.insert(0,'/tmp/claude-0/s/892025117140/scratchpad')
from settle import settle
def f(n,ours,theirs):
    o=ours.replace('css/media layout/layout','css/media css/tableattr layout/layout').replace('layout/floats paint/font','layout/floats layout/tablerows paint/font')
    want=set(ours.split())|set(theirs.split())
    assert set(o.split())==want,(set(o.split())^want)
    return o
settle('Makefile',f)
