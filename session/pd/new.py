#!/usr/bin/env python3
"""tools/pixdiff.py A.png B.png REGIONS -- two drawings of a page compared region by
region: for each line of REGIONS (id x0 y0 x1 y1, as tools/bench/shot.js writes them;
lines starting # skipped), the share of the region's pixels whose colours differ by more
than the tolerance in any channel (anti-aliasing's differences fall within it), and the
largest difference. Prints `ID SHARE% MAX` a region. A region whose id starts `text-`
holds text, which each engine sets a pixel or two apart: of it, the share of its inked
pixels that are anti-aliased greys, in each drawing (text set at its size has about as
many as Chromium's; a drawing scaled up has many more): `ID grey A B`. The PNGs are read
by this script's own decoder (8-bit RGB or RGBA, any filter, not interlaced), so nothing
is installed; what most rows need is done a row at a time, not a byte."""
import struct
import sys
import zlib
from itertools import accumulate

TOLERANCE = 48


def unfilter(f, line, prev, bpp, low, high):
    """a row's bytes, from what its filter left of them and the row above"""
    if f == 2:                                 # up: the two rows added as numbers, no byte's carry into the next
        a, b = int.from_bytes(line, "little"), int.from_bytes(prev, "little")
        return (((a & low) + (b & low)) ^ ((a ^ b) & high)).to_bytes(len(line), "little")
    if f not in (1, 3, 4):
        return line
    out = bytearray(len(line))
    for k in range(bpp):
        if f == 1:                             # left: each channel's running sum
            out[k::bpp] = bytes(map((255).__and__, accumulate(line[k::bpp])))
            continue
        a, c, row = 0, 0, []
        for v, b in zip(line[k::bpp], prev[k::bpp]):
            if f == 3:
                a = (v + (a + b) // 2) & 255
            elif b == c:                       # Paeth's: above is as above to the left, so the left's
                a = (v + a) & 255
            else:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                a = (v + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
            c = b
            row.append(a)
        out[k::bpp] = bytes(row)
    return bytes(out)


def read_png(path):
    """its width, its height and its rows, three bytes a pixel"""
    with open(path, "rb") as f:
        d = f.read()
    if d[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit("pixdiff: %s is no PNG" % path)
    p, w, h, ct, idat = 8, 0, 0, 0, []
    while p < len(d):
        n, t = struct.unpack(">I4s", d[p:p + 8])
        body = d[p + 8:p + 8 + n]
        p += 12 + n
        if t == b"IHDR":
            w, h, depth, ct, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if depth != 8 or ct not in (2, 6) or interlace:
                raise SystemExit("pixdiff: %s is not 8-bit RGB or RGBA, not interlaced" % path)
        elif t == b"IDAT":
            idat.append(body)
    raw = zlib.decompress(b"".join(idat))
    bpp = 3 if ct == 2 else 4
    stride = w * bpp
    if len(raw) < h * (stride + 1):
        raise SystemExit("pixdiff: %s is cut short" % path)
    low, high = int.from_bytes(b"\x7f" * stride, "little"), int.from_bytes(b"\x80" * stride, "little")
    rows, prev = [], bytes(stride)
    for i in range(0, h * (stride + 1), stride + 1):
        prev = unfilter(raw[i], raw[i + 1:i + 1 + stride], prev, bpp, low, high)
        if bpp == 3:
            rows.append(prev)
        else:
            row = bytearray(prev)
            del row[3::4]
            rows.append(bytes(row))
    return w, h, rows


def grey_share(rows, x0, y0, x1, y1):
    """of the region's inked pixels (darker than white), the share that are greys"""
    grey = ink = 0
    for y in range(y0, y1):
        r = rows[y][3 * x0:3 * x1]
        if r.count(255) == len(r):
            continue
        for v in map(sum, zip(r[0::3], r[1::3], r[2::3])):
            if v < 3 * 250:
                ink += 1
                if 3 * 40 <= v <= 3 * 215:
                    grey += 1
    return grey / ink if ink else 0.0


def main():
    if len(sys.argv) != 4:
        raise SystemExit("usage: tools/pixdiff.py A.png B.png REGIONS")
    wa, ha, ra = read_png(sys.argv[1])
    wb, hb, rb = read_png(sys.argv[2])
    for line in open(sys.argv[3]):
        if line.startswith("#") or not line.strip():
            continue
        name, x0, y0, x1, y1 = line.split()
        x0, y0 = max(0, int(x0)), max(0, int(y0))
        x1, y1 = max(x0, min(int(x1), wa, wb)), max(y0, min(int(y1), ha, hb))
        if name.startswith("text-"):
            print("%s grey %.3f %.3f" % (name, grey_share(ra, x0, y0, x1, y1), grey_share(rb, x0, y0, x1, y1)))
            continue
        total, bad, worst = (y1 - y0) * (x1 - x0), 0, 0
        for y in range(y0, y1):
            pa, pb = ra[y][3 * x0:3 * x1], rb[y][3 * x0:3 * x1]
            if pa == pb:
                continue
            d = [abs(p - q) for p, q in zip(pa, pb)]
            for m in map(max, d[0::3], d[1::3], d[2::3]):
                if m > TOLERANCE:
                    bad += 1
                if m > worst:
                    worst = m
        share = 100.0 * bad / total if total else 0.0
        print("%s %.1f%% %d" % (name, share, worst))


if __name__ == "__main__":
    main()
