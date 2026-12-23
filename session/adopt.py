"""adopt.py FROM TO [--dry] -- the objects of one tree of Ambitious taken by another: a unit's object where every file its
compile read (its .d; for a unit that reads the contracts' macros, every contract and the generator too) has the same
bytes in both trees and is older than the object in FROM. The .d comes with it, its paths the other tree's."""
import glob, os, shutil, sys
a, b = (os.path.realpath(x) for x in sys.argv[1:3]); dry = '--dry' in sys.argv
GEN = ['include/amb.pl', 'include/amb.pl.h', 'prolog/amb/gen_c.pl', 'prolog/amb/contract.pl', 'prolog/amb/gen_schema.pl']
def deps(d):
    first = open(d).read().replace('\\\n', ' ').split('\n')[0]
    return first.split(':', 1)[1].split()
def same(x, y):
    try: return open(x, 'rb').read() == open(y, 'rb').read()
    except OSError: return False
took, left = [], []
for d in sorted(glob.glob(a + '/build/obj/*/*.d')):
    unit = d[len(a + '/build/obj/'):-2]; o = d[:-2] + '.o'
    if not os.path.exists(o): left.append(unit + ' (not built)'); continue
    fs = []; macros = False
    for f in deps(d):
        p = os.path.normpath(os.path.join(a, f))
        if p.startswith(a + '/'):
            fs.append(p[len(a) + 1:]); macros |= p == a + '/include/amb.pl'
    if macros: fs += GEN + sorted({os.path.relpath(x, t) for t in (a, b) for x in glob.glob(t + '/contracts/*.pl')})
    why = [f for f in fs if not same(a + '/' + f, b + '/' + f)] or [f + ' newer' for f in fs if os.path.getmtime(a + '/' + f) > os.path.getmtime(o)]
    if why: left.append('%s (%s)' % (unit, ', '.join(why[:2]))); continue
    took.append(unit)
    if dry: continue
    to = b + '/build/obj/' + unit; os.makedirs(os.path.dirname(to), exist_ok=True)
    with open(to + '.d.new', 'w') as f: f.write(open(d).read().replace(a + '/', b + '/'))
    os.replace(to + '.d.new', to + '.d'); shutil.copyfile(o, to + '.o.new'); os.replace(to + '.o.new', to + '.o'); os.utime(to + '.o')
print(len(took), 'taken:', ' '.join(took)); print(len(left), 'left:', ' '.join(left))
