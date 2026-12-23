"""audit.py [N] -- the objects main took from the fast compiler, made again by the pinned one, from the files the cache says they
were made from and no others: at most N of them (all). `same': set down in CACHE/audited; anything else is said, and stays."""
import json, os, shutil, subprocess, sys, tempfile
S = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); C = S + '/objcache'; Q = C + '/queue'; A = C + '/audited'
os.makedirs(A, exist_ok=True); os.makedirs(Q, exist_ok=True); bad = 0
ready = sorted((d for d in os.listdir(Q) if not d.endswith('.new')), key=lambda d: os.stat(Q + '/' + d).st_mtime)
for name in ready[:int(sys.argv[1]) if len(sys.argv) > 1 else None]:
    q = Q + '/' + name; u = json.load(open(q + '/unit.json')); t = q + '/tree'; o = 'build/' + os.path.basename(u['src'])[:-2] + '.o'
    os.makedirs(t + '/build', exist_ok=True)
    env = {k: v for k, v in os.environ.items() if k not in ('CICILANG', 'AMB_CICILANG', 'COCOLOG_LIBRARY', 'AMB_CICILANG_FLAGS')}; env['AMB_ROOT'] = t
    r = subprocess.run(['sh', '-c', '. /home/user/Ambitious/toolchain/env.sh; exec nice -n 19 "$AMB_CICILANG" "$@"', 'sh'] + u['flags'] +
                       ['-I', t + '/include', '-MMD', '-MP', '-MF', o[:-2] + '.d', '-MT', o, '-c', u['src'], '-o', o], cwd=t, env=env,
                       stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try: same = open(t + '/' + o, 'rb').read() == open(C + '/objects/' + name + '.o', 'rb').read()
    except OSError: same = False
    if same:
        open(A + '/' + name, 'w').write(u['src'] + '\n'); shutil.rmtree(q); print('same', u['src'], flush=True)
    else:
        bad += 1; print('NOT THE SAME', u['src'], 'exit', r.returncode, r.stdout.decode('utf8', 'replace')[:300], q, flush=True)
print(len(os.listdir(Q)), 'left in the queue,', len(os.listdir(A)), 'audited'); sys.exit(1 if bad else 0)
