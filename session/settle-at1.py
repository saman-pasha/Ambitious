import sys; sys.path.insert(0,'/tmp/claude-0/s/892025117140/scratchpad')
from settle import *
settle('src/script/script.c',lambda n,o,t:t)
t=read('src/script/script.c')
a="if (m == Element_matches) return jv_bool(css_selector_matches(d, x, data(sel), len(sel)));"; assert t.count(a)==1
t=t.replace(a,"if (m == Element_matches) return jv_bool(css_selector_matches(d, x, x, data(sel), len(sel)));")
a="c = d->node[c].parent) if (css_selector_matches(d, c, data(sel), len(sel))) return sh_wrap(vm, c);"; assert t.count(a)==1
t=t.replace(a,"c = d->node[c].parent) if (css_selector_matches(d, c, x, data(sel), len(sel))) return sh_wrap(vm, c);")
write('src/script/script.c',t)
def co(n,o,t):
    if n==1:
        a='    if (e) return idl_throw_dom(vm, "HierarchyRequestError", "Failed to insert the rule.");\n'; assert a in t
        return t.replace(a,'''    if (e == CSS_OM_E_NESTED)
        return idl_throw_dom(vm, "HierarchyRequestError", "Only conditional nested group rules, style rules, @scope rules,@apply rules, "
                                                          "@private rules, and nested declaration rules may be nested.");
'''+a)
    assert 'greated' in t; return t.replace('greated','greater')
settle('src/script/cssom.c',co)
settle('PLAN.md',lambda n,o,t:o+t)
def perf(n,o,t): return o+row(t,"| the Web's interfaces from one table")+'\n'
settle('docs/performance.md',perf)
