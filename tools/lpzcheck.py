"""LPZ Framegen - pass/fail checks on a console test log (/data/lpz/mihawk.txt, plus auto.txt/boot3.txt if next to it).

    python tools/lpzcheck.py console-tests/p22-test/mihawk.txt [--budget 6.5] [--from 30]

Prints one line per check, PASS / WARN / FAIL, and a per-preset GPU table when the GPU lines carry "fx=" (builds after
v1.2 port). Exit code: 0 all pass, 1 a warning, 2 a failure. Checks:
  start       the injector got to frame generation (no "gancho ocupado", "jogo sumiu", "falha ...", duplicate launcher)
  crash       the crash guard did not fire ("a montagem do tipo N caiu na sessao anterior")
  lock15      no 30 s report with frame gen on and the game at >= 60 ms per frame (the display went back to 30 Hz:
              p20 after 55 min, 15 fps for 10 minutes)
  rate60      the 60 Hz re-assert ("60Hz de novo=N") fires rarely: more than 2 per minute is a false trigger (p22 fired ~100
              times in 90 s while the GPU was simply busy)
  gpu         mean GPU cost of our list with frame gen on and the menu closed is within --budget ms (p21: 6.2 ms)
  late        game frames later than 34.5 ms with frame gen on stay under 40% (p21 over 67 min: 29%)
  overflow    the queue limiter never timed out ("estouros")
GPU and game lines before --from seconds (loading) are ignored. Standard library only.
"""
import argparse, os, re, sys

RX_T = re.compile(r'^t=\s*(\d+) ')
RX_GPU = re.compile(r'GPU nossa lista: media ([\d.]+) ms, max ([\d.]+) ms, parte com vetores \(\+contador\) ([\d.]+) ms \((\d+) quadros'
                    r'(?:.*? fx=(0x[0-9a-f]+|0) menu=(\d) fg=(\d))?')
RX_PROF = re.compile(r'^perfil \(passe:grupos=ms\):(.*)')
RX_GAME = re.compile(r'^t=(\d+) tempo do jogo \(frame gen (LIGADA|desligada)\): media ([\d.]+) ms, max ([\d.]+) ms, atrasados [\d.]+% \((\d+) de (\d+)\)')
RX_RATE = re.compile(r'60Hz de novo=(\d+)')
RX_LIM = re.compile(r'limitador: esperas=\d+ media_us=\d+ estouros=(\d+)')
RX_VER = re.compile(r'lpz framegen mihawk (\S+ )?modo=')
RX_END = re.compile(r'jogo fechou apos (\d+) s')
BAD_START = ('gancho ocupado', 'jogo sumiu', 'falha leitura', 'falha estado', 'falha blob', 'area de codigo ou estado em uso')
PRESETS = {0x31: 'Performance', 0x17: 'Balanced', 0x43: 'Sharp'}


def fxname(fx):
    if fx is None: return '?'
    base = fx & 0x7f
    name = PRESETS.get(base, 'fx %d' % base)
    if fx & 0x80000000: name = 'HDR, generator only'
    elif fx & 0x40000000: name = 'HDR Performance'
    if (fx >> 8) & 3: name += ' + blur %d' % ((fx >> 8) & 3)
    return name


def check(path, budget, t_from):
    lines = open(path, encoding='utf-8', errors='replace').read().splitlines()
    res = []   # (level, name, text)
    t, ver, end = 0, None, None
    gpu = {}   # fx -> [frames, sum, guard_sum, max]
    gpu_menu = 0; guard_pass = {}
    games = []; rate = None; overflow = 0; crash = None; start_bad = []
    last_fx = None
    for ln in lines:
        m = RX_VER.search(ln)
        if m and ver is None: ver = (m.group(1) or 'unknown').strip()
        m = RX_T.match(ln)
        if m: t = int(m.group(1))
        for b in BAD_START:
            if b in ln: start_bad.append(ln.strip())
        if 'caiu na sessao anterior' in ln: crash = ln.strip()
        m = RX_END.search(ln)
        if m: end = int(m.group(1))
        m = RX_RATE.search(ln)
        if m: rate = int(m.group(1))
        m = RX_LIM.search(ln)
        if m: overflow = max(overflow, int(m.group(1)))
        m = RX_GPU.search(ln)
        if m:
            if t < t_from: continue
            mean, mx, vec, n = float(m.group(1)), float(m.group(2)), float(m.group(3)), int(m.group(4))
            fx = int(m.group(5), 16) if m.group(5) else None
            if m.group(6) == '1' or m.group(7) == '0': gpu_menu += 1; last_fx = None; continue   # menu open / frame gen off
            g = gpu.setdefault(fx, [0, 0.0, 0.0, 0.0]); g[0] += n; g[1] += mean * n; g[2] += vec * n; g[3] = max(g[3], mx)
            last_fx = fx; continue
        m = RX_PROF.match(ln)
        if m and last_fx is not None or (m and last_fx is None and not gpu_menu and t >= t_from):
            # Guard = the first 4K pass (480x270 groups) in the profile
            for e in m.group(1).split():
                p = e.split(':')
                if len(p) == 3 and p[2].startswith('480x270='):
                    guard_pass.setdefault(last_fx, []).append(float(p[2].split('=')[1])); break
            continue
        m = RX_GAME.match(ln)
        if m and m.group(2) == 'LIGADA' and int(m.group(1)) >= t_from:
            games.append((int(m.group(1)), float(m.group(3)), int(m.group(5)), int(m.group(6))))
    dur = end if end is not None else t
    # start / crash
    res.append(('FAIL', 'start', '; '.join(start_bad)) if start_bad else ('PASS', 'start', 'version %s, ran %d s' % (ver, dur)))
    res.append(('FAIL', 'crash', crash) if crash else ('PASS', 'crash', 'no crash marker from the previous session'))
    # 15 fps lock
    slow = [g for g in games if g[1] >= 60.0]
    if slow:
        res.append(('FAIL', 'lock15', 'game at >= 60 ms/frame in %d reports: t=%s' % (len(slow), ','.join(str(g[0]) for g in slow[:12]))))
    else:
        res.append(('PASS', 'lock15', 'no 30 Hz lock (%d reports, worst %.1f ms)' % (len(games), max((g[1] for g in games), default=0))))
    # 60 Hz re-assert rate
    if rate is None:
        res.append(('PASS', 'rate60', 'no re-assert counter in this build'))
    else:
        per_min = rate / max(dur / 60.0, 0.5)
        lvl = 'WARN' if per_min > 2 else 'PASS'
        res.append((lvl, 'rate60', '60 Hz set again %d times in %d s (%.1f/min)%s' % (rate, dur, per_min, ' - false triggers?' if lvl == 'WARN' else '')))
    # GPU per preset
    worst = 'PASS'
    for fx, (n, s, vs, mx) in sorted(gpu.items(), key=lambda kv: -kv[1][0]):
        mean = s / n; gp = guard_pass.get(fx, [])
        lvl = 'WARN' if mean > budget else 'PASS'
        if lvl == 'WARN': worst = 'WARN'
        res.append((lvl, 'gpu', '%-22s %5.2f ms mean, %5.2f max, vectors part %4.2f, Guard pass %s  (%d frames)'
                    % (fxname(fx), mean, mx, vs / n, ('%.2f ms' % (sum(gp) / len(gp))) if gp else '-', n)))
    if not gpu: res.append(('WARN', 'gpu', 'no GPU report lines after t=%d' % t_from))
    # late frames
    if games:
        late = sum(g[2] for g in games); tot = sum(g[3] for g in games)
        pct = 100.0 * late / tot if tot else 0
        res.append(('WARN' if pct > 40 else 'PASS', 'late', '%.1f%% of game frames later than 34.5 ms (%d of %d)' % (pct, late, tot)))
    res.append(('WARN', 'overflow', 'queue limiter timed out %d times' % overflow) if overflow else ('PASS', 'overflow', 'limiter never timed out'))
    # neighbours
    d = os.path.dirname(path)
    for name in ('auto.txt', 'boot3.txt'):
        p = os.path.join(d, name)
        if os.path.exists(p):
            txt = open(p, encoding='utf-8', errors='replace').read()
            if 'already running' in txt or 'ja esta aberto' in txt: res.append(('WARN', name, 'duplicate launcher or game already open'))
            if name == 'boot3.txt':
                for ln in txt.splitlines():
                    if 'rc=' in ln and not re.search(r'rc=0\b', ln) and 'aplicada' in ln: res.append(('WARN', 'boot3', ln.strip()))
    return res


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('log'); ap.add_argument('--budget', type=float, default=6.5, help='GPU ms per frame (default 6.5)')
    ap.add_argument('--from', dest='t_from', type=int, default=30, help='ignore the first T seconds (default 30)')
    a = ap.parse_args(argv)
    res = check(a.log, a.budget, a.t_from)
    for lvl, name, text in res: print('%-4s %-9s %s' % (lvl, name, text))
    worst = 2 if any(r[0] == 'FAIL' for r in res) else 1 if any(r[0] == 'WARN' for r in res) else 0
    print(['ALL PASS', 'WARNINGS', 'FAILED'][worst])
    return worst


if __name__ == '__main__':
    sys.exit(main())
