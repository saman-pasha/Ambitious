import sys; sys.path.insert(0,'/tmp/claude-0/s/892025117140/scratchpad')
from settle import *
def units(n,a,b):
    # both sides' units: ours, with theirs' new ones at their places
    t=a
    for x,y in (('html/forms css/css','html/forms html/place css/css'),('js/module js/gc script/script','js/module js/gc js/stack js/json js/fromasync script/script')):
        assert x in t,x; t=t.replace(x,y)
    us=set(t.replace('\\','').replace('UNITS :=','').split()); assert set(a.replace('\\','').replace('UNITS :=','').split())|set(b.replace('\\','').replace('UNITS :=','').split())==us
    return t
settle('Makefile',units)
settle('docs/performance.md',lambda n,a,b:a+b)
settle('tools/bench/script-references.sh',lambda n,a,b:a+'done\n'+b)
