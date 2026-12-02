"""LPZ Framegen - turn one "Capture (test)" dump into PNGs to look at (standard library only).

    python tools/cap2png.py /path/to/cap3_ [--out DIR] [--fmt rg16f|r32f]

Writes <prefix>colour.png (previous | current, 800x450 each), <prefix>mv.png and <prefix>depth.png (1152x648).
Motion vectors: red = x, green = y (128 = still, 1 px of motion = 4 levels, clamped), blue 255 = NaN/inf,
magenta = longer than the frame width (absurd). Depth: grey, brighter = closer (reverse Z), normalised per image.
"""
import argparse, math, os, struct, sys, zlib

W, H = 2304, 1296
CW, CH = 1600, 900          # colour: 1600x900 inside a 1600x1000 linear image


def png(path, w, h, rgb):
    raw = b''.join(b'\0' + bytes(rgb[y * w * 3:(y + 1) * w * 3]) for y in range(h))
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 6)) + ch(b'IEND', b''))


def colour(prefix, out):
    halves = []
    for n in ('anterior', 'atual'):
        p = prefix + n + '.rgba'
        if not os.path.exists(p): return
        d = open(p, 'rb').read()
        halves.append(d)
    w, h = CW // 2, CH // 2
    rgb = bytearray(w * 2 * h * 3)
    for k, d in enumerate(halves):
        for y in range(h):
            row = (y * 2) * CW * 4
            for x in range(w):
                s = row + x * 2 * 4; o = (y * w * 2 + k * w + x) * 3
                rgb[o:o + 3] = d[s:s + 3]
    png(out + 'colour.png', w * 2, h, rgb)


def mv(prefix, out, fmt):
    p = prefix + 'vetores.rgba'
    if not os.path.exists(p): return
    d = open(p, 'rb').read()
    w, h = W // 2, H // 2
    rgb = bytearray(w * h * 3)
    unpack = struct.Struct('<ee' if fmt == 'rg16f' else '<f')
    for y in range(h):
        for x in range(w):
            s = ((y * 2) * W + x * 2) * 4
            v = unpack.unpack_from(d, s)
            vx, vy = (v[0], v[1]) if fmt == 'rg16f' else (v[0], 0.0)
            o = (y * w + x) * 3
            if vx != vx or vy != vy or math.isinf(vx) or math.isinf(vy): rgb[o:o + 3] = b'\x00\x00\xff'
            elif math.hypot(vx, vy) > W: rgb[o:o + 3] = b'\xff\x00\xff'
            else:
                rgb[o] = max(0, min(255, int(128 + vx * 4))); rgb[o + 1] = max(0, min(255, int(128 + vy * 4))); rgb[o + 2] = 0
    png(out + 'mv.png', w, h, rgb)


def depth(prefix, out):
    p = prefix + 'profundidade.rgba'
    if not os.path.exists(p): return
    d = open(p, 'rb').read()
    w, h = W // 2, H // 2
    vals = [struct.unpack_from('<f', d, ((y * 2) * W + x * 2) * 4)[0] for y in range(h) for x in range(w)]
    fin = [v for v in vals if v == v and not math.isinf(v)]
    lo, hi = (min(fin), max(fin)) if fin else (0.0, 1.0)
    span = (hi - lo) or 1.0
    rgb = bytearray(w * h * 3)
    for i, v in enumerate(vals):
        g = 0 if v != v or math.isinf(v) else int(255 * (v - lo) / span)
        rgb[i * 3:i * 3 + 3] = bytes((g, g, g))
    png(out + 'depth.png', w, h, rgb)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('prefix'); ap.add_argument('--out', default=None); ap.add_argument('--fmt', default='rg16f')
    a = ap.parse_args(argv)
    out = os.path.join(a.out, os.path.basename(a.prefix)) if a.out else a.prefix
    if a.out: os.makedirs(a.out, exist_ok=True)
    colour(a.prefix, out); mv(a.prefix, out, a.fmt); depth(a.prefix, out)
    print('wrote %s{colour,mv,depth}.png' % out)
    return 0


if __name__ == '__main__':
    sys.exit(main())
