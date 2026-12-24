"""Numbers per run and phase of tests/input/deck_walk.txt (after the Forza 3 port's race_stats.py).
python tools/deck/walk_stats.py <run>...: reads work/runs/<run>.log (needs --debug_log_frame_timing=100000) and
<run>.mon.txt (tools/deck/monitor.sh). Phases stand / walk: FPS, share of frames over 18 / 25 ms (log times), the GPU
command thread's CPU ms a frame, APU watts, GPU busy, clock of core 0, the busiest threads. "slowest 1 %" = the mean of the slowest hundredth of
the frames, as FPS. Phases called gap / settle are left out. Last: frames over 100 ms and the shaders built in play."""
import collections, re, statistics, sys
from datetime import datetime

TIME = re.compile(r'(\d\d:\d\d:\d\d\.\d+)')
def ts(s): return datetime.strptime(TIME.search(s)[1], '%H:%M:%S.%f')

for run in sys.argv[1:]:
    spans, frames, built, name = {}, collections.defaultdict(list), collections.defaultdict(list), None
    for l in open(f'work/runs/{run}.log', encoding='utf-8', errors='replace'):
        if m := re.search(r'phase: (\w+)', l):
            if name: spans[name][1] = ts(l)
            name = m[1] if m[1] != 'end' else None
            if name in ("gap", "settle"): name = None
            if name: spans[name] = [ts(l), None]
        elif name and '[frame cpu]' in l:
            m = re.search(r'thread_cpu_us=(\d+)', l)
            frames[name].append((ts(l), int(m[1]) if m else 0))
        elif name and (m := re.search(r'A draw needed shader (\w+) .* in ([\d.]+) ms|(Waited) ([\d.]+) ms for the background', l)):
            built[name].append(float(m[2] or m[4]))
    mon = []  # (time, watts, busy, [(percent, name)])
    try:
        for l in open(f'work/runs/{run}.mon.txt'):
            if l.startswith('t '):
                mon.append((ts(l), float(re.search(r'apu ([\d.]+) W', l)[1]), re.search(r'busy (\d*)%', l)[1], [], int((re.search(r'c0 (\d+)', l) or [0, 0])[1])))
            elif mon and (m := re.match(r'\s+([\d.]+)% cpu\d+ (\S+)', l)):
                mon[-1][3].append((float(m[1]), m[2]))
    except OSError: pass
    if not frames: print(run, 'no frames in a phase')
    for phase, fr in frames.items():
        a, b = spans[phase]
        gaps = [(y[0] - x[0]).total_seconds() * 1000 for x, y in zip(fr, fr[1:])]
        dur = (fr[-1][0] - fr[0][0]).total_seconds()
        slow = sorted(gaps)[-max(1, len(gaps) // 100):]
        w = [m for m in mon if b and a <= m[0] < b][1:]  # the first interval began before the phase
        th = collections.defaultdict(float)
        for m in w:
            for p, n in m[3]: th[n] += p / len(w)
        print(f'{run:14} {phase:6} {len(gaps)/dur:5.1f} fps  >18 ms {100*sum(g > 18 for g in gaps)/len(gaps):4.1f}%  '
              f'>25 ms {100*sum(g > 25 for g in gaps)/len(gaps):4.1f}%  worst {max(gaps):4.0f}  slowest 1 % {1000/statistics.mean(slow):4.1f} fps  command thread '
              f'{statistics.mean(c for _, c in fr)/1000:4.1f} ms  apu {statistics.mean(m[1] for m in w) if w else 0:5.2f} W ({len(w)})  '
              f'gpu {statistics.mean(int(m[2] or 0) for m in w) if w else 0:3.0f}%  core 0 {statistics.mean(m[4] for m in w) if w else 0:4.0f} MHz')
        print('   ', ', '.join(f'{n} {p:.0f}%' for n, p in sorted(th.items(), key=lambda x: -x[1])[:7]))
        long = [round(g) for g in gaps if g > 100]
        if long or built[phase]: print(f'    over 100 ms: {long}; built or waited for in play: {[round(x) for x in built[phase] if x >= 5]} ms')
