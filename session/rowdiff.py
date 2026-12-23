import subprocess, difflib, sys, re
def row(c, r):
    t = subprocess.run(['git', '-C', '/home/user/Ambitious', 'show', c + ':docs/limitations.md'], capture_output=True, text=True).stdout
    return [l for l in t.splitlines() if l.startswith('| ' + r)][0]
r = sys.argv[1]; a, h, m = (row(c, r) for c in sys.argv[2:5])
sp = lambda s: re.split(r'(?<=[;,:]) ', s)
for n, x in (('HEAD', h), ('THEIRS', m)):
    print('=====', n, 'against the base')
    A, X = sp(a), sp(x)
    for o, i, j, k, l in difflib.SequenceMatcher(None, A, X, autojunk=False).get_opcodes():
        if o != 'equal': print(' -', ' '.join(A[i:j])[:900]); print(' +', ' '.join(X[k:l])[:1500]); print()
