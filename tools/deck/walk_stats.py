"""Numbers per run and phase of tests/input/deck_walk.txt (after the Forza 3 port's race_stats.py).
python tools/deck/walk_stats.py <run>...: reads work/runs/<run>.log (needs --debug_log_frame_timing=100000) and
<run>.mon.txt (tools/deck/monitor.sh). Phases stand / walk: FPS, share of frames over 18 / 25 ms (log times), the GPU
command thread's CPU ms a frame, APU watts, GPU busy, the busiest threads."""
import collections, re, statistics, sys
from datetime import datetime

TIME = re.compile(r'(\d\d:\d\d:\d\d\.\d+)')
def ts(s): return datetime.strptime(TIME.search(s)[1], '%H:%M:%S.%f')

for run in sys.argv[1:]:
    spans, frames, name = {}, collections.defaultdict(list), None
    for l in open(f'work/runs/{run}.log', encoding='utf-8', errors='replace'):
        if m := re.search(r'phase: (\w+)', l):
            if name: spans[name][1] = ts(l)
            name = m[1] if m[1] != 'end' else None
            if name: spans[name] = [ts(l), None]
        elif name and '[frame cpu]' in l:
            m = re.search(r'thread_cpu_us=(\d+)', l)
            frames[name].append((ts(l), int(m[1]) if m else 0))
    mon = []  # (time, watts, busy, [(percent, name)])
    try:
        for l in open(f'work/runs/{run}.mon.txt'):
            if l.startswith('t '):
                mon.append((ts(l), float(re.search(r'apu ([\d.]+) W', l)[1]), re.search(r'busy (\d*)%', l)[1], []))
            elif mon and (m := re.match(r'\s+([\d.]+)% cpu\d+ (\S+)', l)):
                mon[-1][3].append((float(m[1]), m[2]))
    except OSError: pass
    if not frames: print(run, 'no frames in a phase')
    for phase, fr in frames.items():
        a, b = spans[phase]
        gaps = [(y[0] - x[0]).total_seconds() * 1000 for x, y in zip(fr, fr[1:])]
        dur = (fr[-1][0] - fr[0][0]).total_seconds()
        w = [m for m in mon if b and a <= m[0] < b][1:]  # the first interval began before the phase
        th = collections.defaultdict(float)
        for m in w:
            for p, n in m[3]: th[n] += p / len(w)
        print(f'{run:14} {phase:6} {len(gaps)/dur:5.1f} fps  >18 ms {100*sum(g > 18 for g in gaps)/len(gaps):4.1f}%  '
              f'>25 ms {100*sum(g > 25 for g in gaps)/len(gaps):4.1f}%  worst {max(gaps):4.0f}  command thread '
              f'{statistics.mean(c for _, c in fr)/1000:4.1f} ms  apu {statistics.mean(m[1] for m in w) if w else 0:5.2f} W ({len(w)})  '
              f'gpu {statistics.mean(int(m[2] or 0) for m in w) if w else 0:3.0f}%')
        print('   ', ', '.join(f'{n} {p:.0f}%' for n, p in sorted(th.items(), key=lambda x: -x[1])[:7]))
