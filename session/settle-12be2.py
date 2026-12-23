import sys; sys.path.insert(0,'/tmp/claude-0/s/892025117140/scratchpad')
from settle import *
T='7380208'
def mk(n,o,t):
    assert 'layout/ratio paint' in o and 'layout/ratio layout/floats paint' in t
    r=o.replace('layout/ratio paint','layout/ratio layout/floats paint'); assert 'css/nesting' in r; return r
settle('Makefile',mk)
def lim(n,o,t): return row(o,'| CSS (')+'\n'+row(t,'| Layout (')+'\n'
settle('docs/limitations.md',lim)
def perf(n,o,t): return row(t,'| sizing by ratio')+'\n'+row(o,'| nested rules in the cascade')+'\n'
settle('docs/performance.md',perf)
def plan(n,o,t): return o.replace("12be's floats between collapsing margins and tables (being built)","12be's tables (being built)")
settle('PLAN.md',plan)
