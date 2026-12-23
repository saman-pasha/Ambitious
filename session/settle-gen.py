import sys; sys.path.insert(0,'/tmp/claude-0/s/892025117140/scratchpad')
from settle import *
NEW='no anonymous parts are made (CSS 2.1, 17.2.1: text or a block straight in a `display: table`, a group or a row is not laid out, a cell, a row or a caption outside a table is a block; a `::before` or `::after` of `display: table` is a box as wide as its text), '
def lim(n,o,t):
    a='Greek and Cyrillic are cased); of tables: '
    assert o.count(a)==1 and t.count(NEW)==1 and NEW not in o
    return o.replace(a,a+NEW)
settle('docs/limitations.md',lim)
