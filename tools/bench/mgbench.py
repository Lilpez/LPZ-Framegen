"""LPZ Framegen - replay Balanced (MihawkGen network + RCAS + Guard) on the PC, on a console capture.

    python tools/bench/mgbench.py --capture console-tests/cap1/cap3_ [--out DIR] [--set FILE:OLD=>NEW ...]

The pass list is source/mihawk/mkpipe.py's (the same one the PS5 runs), with the network's SPIR-V from source/mihawk and
the Guard chain from source/vg compiled like tools/bench/bench.py. UI passes (counter, menu, box copies, snapshot) are
left out. Writes side-by-side PNGs (previous | network only / current | network + Guard) and prints the mean brightness
of each frame: a generated frame should sit between the previous and the current one.
GPL-3.0-or-later. Standard library only.
"""
import argparse, os, runpy, struct, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
MH = os.path.join(ROOT, 'source', 'mihawk')
sys.path.insert(0, HERE)
import bench   # compile_all, png, tool, cd

W4, H4, RW, RH = 3840, 2160, 2304, 1296
cd = bench.cd
# kernel name -> (SPIR-V in source/mihawk, specialisation constants), as source/mihawk/compile.sh builds them
def kernel_spv(name):
    if name == 'down': return 'nn_downsample.comp.spv', [4, 4]
    if name == 'pool': return 'nn_pool.comp.spv', []
    if name == 'prep': return 'nn_prep_ns.spv', []
    if name == 'update': return 'nn_update.comp.spv', []
    if name in ('final_C', 'rcas'): return name + '.spv', []
    if name.startswith('conv_'): return 'nn_conv_ps5.spv', [int(x) for x in name.split('_')[1:]]
    return None, None


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--capture', required=True); ap.add_argument('--out', default=os.path.join(ROOT, 'build', 'mgbench'))
    ap.add_argument('--set', action='append', default=[]); ap.add_argument('--crop', default='1200,500,1400')
    ap.add_argument('--no-guard', action='store_true')
    a = ap.parse_args(argv)
    os.makedirs(a.out, exist_ok=True)
    cap = os.path.abspath(a.capture)
    vkrun = bench.tool('vkrun', 'VKRUN', os.path.join(ROOT, 'build', 'vkrun.exe'))
    spv = bench.compile_all(os.path.join(a.out, 'spv'), a.set)
    mp = runpy.run_path(os.path.join(MH, 'mkpipe.py'), run_name='mkpipe')   # also rewrites pipe.h/weights.bin (identical)
    L = []
    # inputs: the capture's colour (1600x900 -> 4K), vectors and depths
    L += ['image CPS 1600 1000 rgba8 %s' % (cap + 'anterior.rgba'), 'image CCS 1600 1000 rgba8 %s' % (cap + 'atual.rgba')]
    for n in ('C0', 'C2', 'GEN', 'NET', 'H2'): L.append('image %s %d %d rgba8' % (n, W4, H4))
    L.append('image MV2 %d %d rg16f %s' % (RW, RH, cap + 'vetores.rgba'))
    L += ['image DPF %d %d r32f %s' % (RW, RH, cap + 'profundidade.rgba'), 'image DPP %d %d r32f %s' % (RW, RH, cap + 'prof_anterior.rgba')]
    L += ['image DP2 %d %d r32f' % (RW, RH), 'image DP0 %d %d r32f' % (RW, RH), 'image DPZ %d %d r32f' % (RW, RH)]
    for n in ('KEY', 'IDXA', 'IDXB'): L.append('buffer %s %d' % (n, RW * RH * 4))
    L.append('buffer EXTB 256')
    L.append('buffer WEIGHTS %d %s' % (os.path.getsize(os.path.join(MH, 'weights.bin')), os.path.join(MH, 'weights.bin')))
    for i, im in enumerate(mp['images']):
        fmt = {71: 'rgba16f', 56: 'rgba8'}[im['fmt']]
        L.append('image IMG%d %d %d %s%s' % (i, im['w'], im['h'], fmt, ' layers=%d' % im['layers'] if im['layers'] > 1 else ''))
    L += ['image SBS 1920 1080 rgba8', 'image SBSC 1920 1080 rgba8']
    g4 = (cd(W4, 8), cd(H4, 8))
    for src, dst in (('CPS', 'C0'), ('CCS', 'C2')):
        L.append('pass %s %d %d - S,T:%s,I:%s' % (spv['up'], g4[0], g4[1], src, dst))
    L.append('pass %s %d %d %d,%d T:DPF,I:DP2' % (spv['vg_savedp'], cd(RW, 8), cd(RH, 8), RW, RH))
    L.append('pass %s %d %d %d,%d T:DPP,I:DP0' % (spv['vg_savedp'], cd(RW, 8), cd(RH, 8), RW, RH))
    name = lambda i: {-1: 'C0', -2: 'C2', -3: 'GEN', -10: 'WEIGHTS'}.get(i, 'IMG%d' % i)
    nnet = 0
    for p in mp['passes']:
        if p['mode'] != 0: continue                          # UI and capture passes
        kn = mp['kernels'][p['k']]['name']
        f, spec = kernel_spv(kn)
        if f is None: continue                               # boxcopy (clean "previous" under the counter)
        binds = ','.join(('C' if t == 'S' else t) + ':' + name(i) for t, i in p['binds'])
        push = ','.join(str(x) for x in p['push']) or '-'
        L.append('pass %s %d %d %s %s%s' % (os.path.join(MH, f), p['gx'], p['gy'], push, binds, ' spec=' + ','.join(map(str, spec)) if spec else ''))
        nnet += 1
    L.append('pass %s %d %d - T:GEN,T:GEN,I:NET' % (spv['blend'], g4[0], g4[1]))   # keep the network-only frame
    if not a.no_guard:   # Guard, as in Balanced (mklsfg HYB section)
        g = '%d %d %d,%d' % (cd(RW, 8), cd(RH, 8), RW, RH)
        V = lambda n, b, grid=g: L.append('pass %s %s %s' % (spv[n], grid, b))
        V('vg_clear', 'B:KEY,B:IDXA,B:EXTB'); V('vg_ext', 'T:MV2,T:DP2,T:DP0,T:DPZ,B:EXTB')
        V('vg_splat1', 'T:MV2,T:DP2,B:KEY,B:EXTB'); V('vg_splat2', 'T:MV2,T:DP2,B:KEY,B:IDXA,B:EXTB')
        x, y = 'IDXA', 'IDXB'
        for fs in ('fg', 32, 16, 8, 4, 2, 1): V('vg_fill_%s' % fs, 'T:DP2,B:%s,B:%s,B:EXTB' % (x, y)); x, y = y, x
        V('vg_guard', 'S,T:C0,T:C2,T:MV2,T:DP2,T:DP0,T:H2,B:%s,B:EXTB,I:GEN' % x, '%d %d %d,%d' % (g4[0], g4[1], RW, RH))
    crop = tuple(int(v) for v in a.crop.split(','))
    L.append('pass %s 240 135 0,0,0 S,T:C0,T:NET,T:C2,I:SBS' % spv['sbs'])
    L.append('pass %s 240 135 %d,%d,%d S,T:NET,T:GEN,T:C2,I:SBSC' % ((spv['sbs'],) + crop))
    for n in ('SBS', 'SBSC', 'C0', 'C2', 'NET', 'GEN'): L.append('save %s %s' % (n, os.path.join(a.out, n.lower() + '.bin')))
    L.append('save IMG%d %s' % (mp['RASC'], os.path.join(a.out, 'draft.bin')))   # final_C output, before RCAS
    jp = os.path.join(a.out, 'job.txt'); open(jp, 'w').write('\n'.join(L) + '\n')
    r = subprocess.run([vkrun, jp], capture_output=True, text=True)
    if r.returncode: sys.exit('vkrun failed:\n' + r.stdout[-3000:] + r.stderr[-3000:])
    ms = sum(float(l.split()[-2]) for l in r.stdout.splitlines() if l.startswith('pass'))
    def mean_luma(n, step=7):
        d = open(os.path.join(a.out, n + '.bin'), 'rb').read(); s = 0.0; c = 0
        for o in range(0, len(d), 4 * step): s += 0.299 * d[o] + 0.587 * d[o + 1] + 0.114 * d[o + 2]; c += 1
        return s / c
    y = {n: mean_luma(n) for n in ('c0', 'c2', 'net', 'gen', 'draft')}
    mid = (y['c0'] + y['c2']) / 2
    print('network passes %d, all passes %.1f ms on this PC' % (nnet, ms))
    print('mean brightness: previous %.2f  current %.2f  (midpoint %.2f)' % (y['c0'], y['c2'], mid))
    print('  final_C draft  %.2f  (%+.2f, %+.1f%%)' % (y['draft'], y['draft'] - mid, 100 * (y['draft'] - mid) / mid))
    print('  + RCAS         %.2f  (%+.2f, %+.1f%%)' % (y['net'], y['net'] - mid, 100 * (y['net'] - mid) / mid))
    print('  network+Guard  %.2f  (%+.2f, %+.1f%%)' % (y['gen'], y['gen'] - mid, 100 * (y['gen'] - mid) / mid))
    def bright(n, thr=60, step=3):   # pixels above a brightness: moving bright things should keep their size
        d = open(os.path.join(a.out, n + '.bin'), 'rb').read(); c = 0
        for y in range(0, H4, step):
            b = y * W4 * 4
            for x in range(0, W4, step):
                o = b + x * 4
                if 0.299 * d[o] + 0.587 * d[o + 1] + 0.114 * d[o + 2] > thr: c += 1
        return c
    bc = {n: bright(n) for n in ('c0', 'c2', 'net', 'gen')}; bm = (bc['c0'] + bc['c2']) / 2
    print('bright pixels (>60): previous %d current %d | network %+.1f%% | network+Guard %+.1f%%' % (bc['c0'], bc['c2'], 100 * (bc['net'] - bm) / bm, 100 * (bc['gen'] - bm) / bm))
    for n, f in (('sbs', 'sbs.png'), ('sbsc', 'sbs_crop.png')):
        bench.png(os.path.join(a.out, f), 1920, 1080, open(os.path.join(a.out, n + '.bin'), 'rb').read())
    print('images: %s' % os.path.join(a.out, 'sbs_crop.png'))


if __name__ == '__main__':
    main()
