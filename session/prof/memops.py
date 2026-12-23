"""memops.py IN.ll OUT.ll [LEAST] -- each whole-object store of zeros a memset, each load and store of a whole object with only address computations between a memcpy, for types of LEAST scalars or more"""
import re, sys
src, dst, least = sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 64
t = open(src, errors='replace').read().split('\n'); types = {}
for l in t:
    m = re.match(r'(%(?:"[^"]+"|[^ ]+)) = type (.*)$', l)
    if m: types[m.group(1)] = m.group(2)
memo = {}
def count(ty):
    ty = ty.strip()
    if ty in memo: return memo[ty]
    if ty.startswith('%'):
        memo[ty] = 1; r = count(types.get(ty, 'i8')); memo[ty] = r; return r
    m = re.match(r'\[(\d+) x (.*)\]$', ty)
    if m: r = int(m.group(1)) * count(m.group(2)); memo[ty] = r; return r
    if ty.startswith('{') or ty.startswith('<{'):
        s = ty.strip('<>').strip()[1:-1]; d = 0; parts = []; cur = ''
        for ch in s:
            if ch in '[{<(': d += 1
            if ch in ']}>)': d -= 1
            if ch == ',' and d == 0: parts.append(cur); cur = ''
            else: cur += ch
        if cur.strip(): parts.append(cur)
        r = sum(count(p) for p in parts); memo[ty] = r; return r
    return 1
def size(ty): return 'ptrtoint (ptr getelementptr (%s, ptr null, i32 1) to i64)' % ty
T = r'(%(?:"[^"]+"|[A-Za-z][^ ,]*)|\[[0-9]+ x .*?\])'
z = c = 0; out = []; loads = {}
for l in t:
    if not l.startswith('  '): loads = {}; out.append(l); continue
    m = re.match(r'  store ' + T + r' zeroinitializer, ptr ([^,]+)(?:, align (\d+))?$', l)
    if m and count(m.group(1)) >= least:
        z += 1; out.append('  call void @llvm.memset.p0.i64(ptr %s%s, i8 0, i64 %s, i1 false)' % ('align %s ' % m.group(3) if m.group(3) else '', m.group(2), size(m.group(1)))); loads = {}; continue
    m = re.match(r'  store ' + T + r' (%[^ ,]+), ptr ([^,]+)(?:, align (\d+))?$', l)
    if m and m.group(2) in loads and count(m.group(1)) >= least:
        q = loads[m.group(2)]; c += 1; out.append('  call void @llvm.memcpy.p0.p0.i64(ptr %s, ptr %s, i64 %s, i1 false)' % (m.group(3), q, size(m.group(1)))); loads = {}; continue
    m = re.match(r'  (%[^ ]+) = load ' + T + r', ptr ([^,]+)(?:, align (\d+))?$', l)
    if m: 
        if count(m.group(2)) >= least: loads[m.group(1)] = m.group(3)
    elif not re.match(r'  %[^ ]+ = (load|getelementptr|extractvalue|icmp|zext|sext|add|sub|mul|trunc|bitcast|ptrtoint|inttoptr|and|or)\b', l): loads = {}
    out.append(l)
s = '\n'.join(out)
for d in ('declare void @llvm.memset.p0.i64(ptr, i8, i64, i1)', 'declare void @llvm.memcpy.p0.p0.i64(ptr, ptr, i64, i1)'):
    if d.split('(')[0] not in s: s += '\n' + d + '\n'
open(dst, 'w').write(s); print('%d stores of zeros, %d copies' % (z, c))
