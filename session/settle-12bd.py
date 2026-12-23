import re
R = '/home/user/Ambitious/'
rd = lambda f: open(R + f, encoding='utf-8').read()
def wr(f, t): open(R + f, 'w', encoding='utf-8').write(t)
HUNK = re.compile(r'<<<<<<< HEAD\n(.*?)=======\n(.*?)>>>>>>> 46c9a74\n', re.S)
# Makefile: both units
t = rd('Makefile'); (h, m), = HUNK.findall(t)
u = h.replace('css/css css/cssom ', 'css/css css/nesting css/cssom '); assert u != h and 'layout/ratio' in u
want = set(h.split()) | set(m.split()); assert set(u.split()) == want, set(u.split()) ^ want
wr('Makefile', HUNK.sub(lambda _: u, t))
# limitations: the CSS row is theirs with ours' two edits, the Layout row ours
t = rd('docs/limitations.md'); (h, m), = HUNK.findall(t); hc, hl = h.splitlines(); mc, ml = m.splitlines()
for a, b in (('252 have no entry', '249 have no entry'), ('among them `aspect-ratio`, multi-column', 'among them multi-column'), (' `tab-size`, `text-align-last`,', '')):
    assert mc.count(a) == 1 and hc.count(a) == 0, a; mc = mc.replace(a, b)
wr('docs/limitations.md', HUNK.sub(lambda _: mc + '\n' + hl + '\n', t))
# performance: both rows
t = rd('docs/performance.md'); (h, m), = HUNK.findall(t); wr('docs/performance.md', HUNK.sub(lambda _: h + m, t))
# the plan: both entries, and what is to come
t = rd('PLAN.md'); hs = HUNK.findall(t); assert len(hs) == 2
L = '''  - of CSS: 12be's floats between collapsing margins and tables (being built), 12bk what Chromium 159 changed since
    153, 12bh layout's and interaction's remaining properties, 12bi paint's and text's, 12bj anchors, scroll-driven
    animations and view transitions, the pseudo-classes the matcher does not know (`docs/limitations.md`); of
    JavaScript: 12bf errors' stacks and deep
'''
out = [hs[0][0] + hs[0][1], L]; wr('PLAN.md', HUNK.sub(lambda _: out.pop(0), t))
