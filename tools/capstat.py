"""LPZ Framegen - statistics of "Capture (test)" dumps: are the game's motion vectors and depth still valid at the flip?
(workstream B0 step 0: ps5-mvfg PR #43 found NaN and 40,000 px vectors at the flip at 50% resolution.)

    python tools/capstat.py /path/to/cap1_            (prefix of one capture: cap1_vetores.rgba, cap1_profundidade.rgba, ...)
    python tools/capstat.py /path/to/dir              (every capture in a folder)

The vector dump is the raw 32 bits per pixel of the game's texture (rawmvf), format not yet confirmed, so both likely
readings are reported: two 16-bit floats (RG16F) and one 32-bit float. Depth is read as a 32-bit float (reverse Z).
Render size defaults to 2304x1296 (60%). Standard library only.
"""
import glob, math, os, struct, sys

W, H = 2304, 1296


def load(path, n):
    d = open(path, 'rb').read()
    if len(d) < n * 4: raise SystemExit('%s: %d bytes, expected %d' % (path, len(d), n * 4))
    return d[:n * 4]


def stats_pairs(vals, limit):
    nan = big = zero = n = 0; mags = []
    for x, y in vals:
        n += 1
        if x != x or y != y or math.isinf(x) or math.isinf(y): nan += 1; continue
        m = math.hypot(x, y)
        if m == 0: zero += 1
        if m > limit: big += 1
        mags.append(m)
    mags.sort()
    q = lambda f: mags[min(len(mags) - 1, int(f * len(mags)))] if mags else float('nan')
    return dict(n=n, nan_pct=100.0 * nan / n, big_pct=100.0 * big / n, zero_pct=100.0 * zero / n, p50=q(0.5), p99=q(0.99), max=mags[-1] if mags else float('nan'))


def one(prefix, w=W, h=H):
    n = w * h
    mvp = prefix + 'vetores.rgba'
    out = ['capture %s' % os.path.basename(prefix)]
    if os.path.exists(mvp):
        raw = load(mvp, n)
        rg16 = struct.iter_unpack('<ee', raw)
        s = stats_pairs(rg16, w)                       # a vector longer than the frame width is absurd
        out.append('  vectors as RG16F: NaN/inf %.3f%%  > %d px %.3f%%  zero %.1f%%  |v| p50 %.2f p99 %.2f max %.1f' % (s['nan_pct'], w, s['big_pct'], s['zero_pct'], s['p50'], s['p99'], s['max']))
        f32 = ((v[0], 0.0) for v in struct.iter_unpack('<f', raw))
        s = stats_pairs(f32, w)
        out.append('  vectors as R32F:  NaN/inf %.3f%%  > %d px %.3f%%  zero %.1f%%  |v| p50 %.2f p99 %.2f max %.1f' % (s['nan_pct'], w, s['big_pct'], s['zero_pct'], s['p50'], s['p99'], s['max']))
    for name in ('profundidade', 'prof_anterior'):
        p = prefix + name + '.rgba'
        if not os.path.exists(p): continue
        v = [x[0] for x in struct.iter_unpack('<f', load(p, n))]
        bad = sum(1 for x in v if x != x or math.isinf(x) or x < 0 or x > 1)
        zero = sum(1 for x in v if x == 0)
        out.append('  %-13s outside 0..1 or NaN %.3f%%  zero %.1f%%' % (name, 100.0 * bad / n, 100.0 * zero / n))
    return '\n'.join(out)


def main(argv):
    if len(argv) != 1: print(__doc__); return 2
    a = argv[0]
    prefixes = sorted({p[:-len('vetores.rgba')] for p in glob.glob(os.path.join(a, '*vetores.rgba'))}) if os.path.isdir(a) else [a]
    if not prefixes: print('no *vetores.rgba in %s' % a); return 1
    for p in prefixes: print(one(p))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
