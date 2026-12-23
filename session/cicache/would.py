"""would.py ROOT FRONT -- which units of a tree the cache has, from its sources as they are"""
import importlib.util, importlib.machinery, os, sys, glob
root, front = os.path.realpath(sys.argv[1]), sys.argv[2]
m = importlib.util.module_from_spec(importlib.util.spec_from_loader('c', importlib.machinery.SourceFileLoader('c', front + '/bin/cicilang'))); m.__spec__.loader.exec_module(m)
os.chdir(root); yes, no = [], []
for c in sorted(glob.glob('src/*/*.c')):
    u = c[4:-2]; o = 'build/obj/' + u
    cmd = m.Command(('--no-kb -O2 --target=x86_64-linux-gnu -I %s/include -MMD -MP -MF %s.d -MT %s.o -c %s -o %s.o' % (root, o, o, c, o)).split())
    (yes if m.lookup(root, m.key_of(root, cmd), m.contracts_of(root)) else no).append(u)
print(len(yes), 'in the cache; not:', ' '.join(no))
