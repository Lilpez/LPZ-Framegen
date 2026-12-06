"""LPZ Framegen - summarise /data/lpz/mihawk.txt from a console test into one results-table row.

    python tools/lpzlog.py mihawk.txt [--from T] [--to T] [--label NAME] [--md]

Reads the periodic lines the injector writes (see source/mihawk/main.c):
  every 10 s  GPU nossa lista: media X ms, max Y ms, parte com vetores (+contador) Z ms (N quadros; ...)
  every 30 s  t=T tempo do jogo (frame gen LIGADA|desligada): media X ms, max Y ms, atrasados P% (L de N)
              t=T tropecos: B em N quadros do jogo (P%), fila_max=Q, quadros extras: E
GPU lines carry no timestamp; they are attributed to the most recent t= seen (10 s grain), which is enough to cut
off the loading period with --from. Means are weighted by frame counts, maxima are maxima.
GPU part 'com vetores' is Guard plus the FPS counter.
"""
import re, sys, argparse

RX_T = re.compile(r'^t=(\d+) ')
RX_GPU = re.compile(r'GPU nossa lista: media ([\d.]+) ms, max ([\d.]+) ms, parte com vetores \(\+contador\) ([\d.]+) ms \((\d+) quadros')
RX_GAME = re.compile(r'^t=(\d+) tempo do jogo \(frame gen (LIGADA|desligada)\): media ([\d.]+) ms, max ([\d.]+) ms, atrasados [\d.]+% \((\d+) de (\d+)\)')
RX_TRIP = re.compile(r'^t=(\d+) tropecos: (\d+) em (\d+) quadros do jogo')
RX_VER = re.compile(r'lpz framegen mihawk (\S+ )?modo=')


def parse(lines, t_from=0, t_to=10**9):
    t = 0
    gpu = dict(n=0, sum=0.0, vsum=0.0, max=0.0)
    game = {k: dict(n=0, late=0, sum=0.0, max=0.0) for k in ('on', 'off')}
    trip = dict(bad=0, n=0)
    info = dict(version=None, lines=0)
    for line in lines:
        line = line.rstrip('\r\n')
        m = RX_VER.search(line)
        if m and info['version'] is None: info['version'] = (m.group(1) or 'v1.1.1 (no version string)').strip()
        m = RX_T.match(line)
        if m: t = int(m.group(1))
        inside = t_from <= t <= t_to
        m = RX_GPU.search(line)
        if m and inside:
            mean, mx, vec, n = float(m.group(1)), float(m.group(2)), float(m.group(3)), int(m.group(4))
            gpu['n'] += n; gpu['sum'] += mean * n; gpu['vsum'] += vec * n; gpu['max'] = max(gpu['max'], mx)
            info['lines'] += 1
            continue
        m = RX_GAME.match(line)
        if m and inside:
            g = game['on' if m.group(2) == 'LIGADA' else 'off']
            mean, mx, late, n = float(m.group(3)), float(m.group(4)), int(m.group(5)), int(m.group(6))
            g['n'] += n; g['late'] += late; g['sum'] += mean * n; g['max'] = max(g['max'], mx)
            continue
        m = RX_TRIP.match(line)
        if m and inside:
            trip['bad'] += int(m.group(2)); trip['n'] += int(m.group(3))
    out = dict(version=info['version'], gpu_lines=info['lines'])
    out['gpu_mean'] = gpu['sum'] / gpu['n'] if gpu['n'] else None
    out['gpu_max'] = gpu['max'] if gpu['n'] else None
    out['guard_mean'] = gpu['vsum'] / gpu['n'] if gpu['n'] else None
    for k in ('on', 'off'):
        g = game[k]
        out['game_%s_mean' % k] = g['sum'] / g['n'] if g['n'] else None
        out['game_%s_max' % k] = g['max'] if g['n'] else None
        out['game_%s_late_pct' % k] = 100.0 * g['late'] / g['n'] if g['n'] else None
        out['game_%s_frames' % k] = g['n']
    out['stutter_pct'] = 100.0 * trip['bad'] / trip['n'] if trip['n'] else None
    out['stutters'], out['stutter_frames'] = trip['bad'], trip['n']
    return out


COLS = [('GPU ms mean', 'gpu_mean'), ('GPU ms max', 'gpu_max'), ('Guard ms', 'guard_mean'),
        ('game ms on', 'game_on_mean'), ('game ms off', 'game_off_mean'), ('late % on', 'game_on_late_pct'),
        ('late % off', 'game_off_late_pct'), ('stutter %', 'stutter_pct')]


def fmt(v): return '-' if v is None else '%.2f' % v


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('log'); ap.add_argument('--from', dest='t_from', type=int, default=0)
    ap.add_argument('--to', dest='t_to', type=int, default=10**9); ap.add_argument('--label', default=None)
    ap.add_argument('--md', action='store_true', help='print a Markdown table row (with header)')
    a = ap.parse_args(argv)
    with open(a.log, encoding='utf-8', errors='replace') as f: r = parse(f, a.t_from, a.t_to)
    label = a.label or r['version'] or a.log
    if a.md:
        print('| build | ' + ' | '.join(c for c, _ in COLS) + ' |'); print('|' + ' --- |' * (len(COLS) + 1))
        print('| %s | ' % label + ' | '.join(fmt(r[k]) for _, k in COLS) + ' |')
    else:
        print('build: %s' % label)
        for c, k in COLS: print('  %-12s %s' % (c, fmt(r[k])))
        print('  frames: game on %d, off %d; stutters %d of %d; GPU report lines %d' % (r['game_on_frames'], r['game_off_frames'], r['stutters'], r['stutter_frames'], r['gpu_lines']))
    return 0


if __name__ == '__main__':
    sys.exit(main())
