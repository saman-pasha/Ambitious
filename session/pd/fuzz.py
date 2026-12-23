# fuzz.py N -- N pairs of pictures, each row by a filter of its own, compared by the old tool and the new: decoded rows, and the printed lines
import importlib.util, io, random, struct, sys, zlib, contextlib
S = '/tmp/claude-0/s/892025117140/scratchpad/pd/'
def load(n):
    sp = importlib.util.spec_from_file_location(n, S + n + '.py'); m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m); return m
old, new = load('old'), load('new'); r = random.Random(7)
def paeth(a, b, c):
    p = a + b - c; pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    return a if pa <= pb and pa <= pc else b if pb <= pc else c
def picture(path, w, h, bpp, base=None):
    pal = [bytes(r.choice([255, 0, 128, r.randrange(256)]) for _ in range(bpp)) for _ in range(r.choice([2, 5, 40]))]
    rows = []
    for y in range(h):
        if base and r.random() < .7: row = bytearray(base[y])
        elif rows and r.random() < .5: row = bytearray(rows[-1])
        else:
            row = bytearray()
            while len(row) < w * bpp: row += r.choice(pal) * r.choice([1, 2, 9, 60])
            row = row[:w * bpp]
        for _ in range(r.choice([0, 0, 3])): row[r.randrange(len(row))] = r.randrange(256)
        rows.append(row)
    raw = b''; prev = bytes(w * bpp)
    for row in rows:
        f = r.randrange(5); raw += bytes([f])
        for x in range(len(row)):
            a = row[x - bpp] if x >= bpp else 0; b = prev[x]; c = prev[x - bpp] if x >= bpp else 0
            raw += bytes([(row[x] - [0, a, b, (a + b) // 2, paeth(a, b, c)][f]) & 255])
        prev = bytes(row)
    z = zlib.compress(raw); ch = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    k = r.randrange(1, len(z))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2 if bpp == 3 else 6, 0, 0, 0)) + ch(b'IDAT', z[:k]) + ch(b'IDAT', z[k:]) + ch(b'IEND', b''))
    return rows
def said(m, args):
    sys.argv = ['x'] + args; o = io.StringIO()
    with contextlib.redirect_stdout(o): m.main()
    return o.getvalue()
n = int(sys.argv[1]); lines = 0
for i in range(n):
    w, h = r.randrange(1, 90), r.randrange(1, 40); ba, bb = r.choice([3, 4]), r.choice([3, 4]); a, b = S + 'fa.png', S + 'fb.png'
    ra = picture(a, w, h, ba); rb = picture(b, w + r.choice([0, 0, 5]), h + r.choice([0, 0, 4]), bb, ra if ba == bb and False else None)
    for p, rows, k in ((a, ra, ba), (b, rb, bb)):
        want = [bytes(v for j, v in enumerate(row) if k == 3 or j % 4 != 3) for row in rows]
        assert [bytes(x) for x in old.read_png(p)[3]] == [bytes(x) for x in rows], 'the maker itself'
        assert new.read_png(p)[2] == want, ('decoded', i)
    with open(S + 'fr', 'w') as f:
        f.write('# regions\n')
        for j in range(8):
            x0, y0 = r.randrange(-3, w + 3), r.randrange(-3, h + 3)
            f.write('%s%d %d %d %d %d\n' % (r.choice(['text-', 'r']), j, x0, y0, x0 + r.randrange(0, 60), y0 + r.randrange(0, 30)))
        f.write('all 0 0 1000 1000\ntext-all 0 0 1000 1000\n')
    o, m = said(old, [a, b, S + 'fr']), said(new, [a, b, S + 'fr']); lines += o.count('\n')
    assert o == m, (i, o, m)
    if i % 3 == 0:
        o, m = said(old, [a, a, S + 'fr']), said(new, [a, a, S + 'fr']); assert o == m
print(n, 'pairs,', lines, 'lines: the same')
