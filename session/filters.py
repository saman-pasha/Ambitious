import struct, sys, zlib, collections, glob
def rows(path):
    d = open(path, 'rb').read(); p = 8; idat = b''
    while p < len(d):
        n, t = struct.unpack('>I4s', d[p:p+8]); body = d[p+8:p+8+n]; p += 12 + n
        if t == b'IHDR': w, h, depth, ct, _, _, il = struct.unpack('>IIBBBBB', body)
        elif t == b'IDAT': idat += body
    raw = zlib.decompress(idat); st = w * (3 if ct == 2 else 4) + 1
    return w, h, ct, collections.Counter(raw[i * st] for i in range(h))
for pat in sys.argv[1:]:
    tot = collections.Counter(); cts = collections.Counter(); n = 0
    for f in glob.glob(pat):
        w, h, ct, c = rows(f); tot += c; cts[ct] += 1; n += 1
    print(pat, n, 'pictures; colour types', dict(cts), '; rows by filter', dict(tot))
