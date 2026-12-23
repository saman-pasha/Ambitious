import sys; sys.path.insert(0,'/tmp/claude-0/s/892025117140/scratchpad')
from settle import *
def mk(n,o,t):
    r=o.replace(' net/h2 net/net ',' net/h2 net/cors net/net ').replace(' script/view script/fetch ',' script/view script/cors script/fetch '); assert r.count('cors')==2; return r
settle('Makefile',mk)
def co(n,o,t): assert o=='' ; return ''
settle('src/script/cssom.c',co)
c=read('src/script/cssom.c')
a='''    m->sheets[s].clean = co_same_origin(data(doc), abs);
    uint32_t res = co_url_resource(h->nt, abs);
'''; assert c.count(a)==1
c=c.replace(a,'''    uint32_t res = co_url_resource(h->nt, abs);
    m->sheets[s].clean = co_clean(h->nt, res, data(doc), abs);
'''); write('src/script/cssom.c',c)
settle('src/script/host.h',lambda n,o,t:o.replace('HK_WINDOW_NAMES }','HK_WINDOW_NAMES, HK_UPLOAD }'))
def sc(n,o,t):
    if n==1: return o+t
    return o
settle('src/script/script.c',sc)
c=read('src/script/script.c'); a='kind <= SH_TASK_NOTE) script_fetch_task'; assert c.count(a)==1; write('src/script/script.c',c.replace(a,'kind <= SH_TASK_BODY) script_fetch_task'))
settle('tests/integ/script-gc.sh',lambda n,o,t:o.replace('for g in script script-cssom','for g in script script-cors script-cssom'))
settle('docs/performance.md',lambda n,o,t:o+row(t,"| what another origin's server permits")+'\n')
def pl(n,o,t):
    if n==1: return o+t
    return '''    `document.location` or `IntersectionObserver`); React 19 from a module CDN 0 of 22, then 22 of 22 with CORS,
    and a React 18 page whose `fetch` asks another host 45 of 49, then 49;
  - **12at the core platform**: item 1, the interfaces, is done (above) but for `fetch`'s five, which join the
    table now that 12bo's permissions are in; item 2, events (`EventTarget`, every event's constructor, `on*` handlers, `ErrorEvent`,
'''
settle('PLAN.md',pl)
