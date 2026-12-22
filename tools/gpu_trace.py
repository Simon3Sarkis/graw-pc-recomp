"""Where a frame's GPU time goes, from vulkan_gpu_timestamp_per_draw traces: gpu_trace.py <log> [rows]

For each traced frame: the time per kind of work, and the most expensive shader pairs with their number of draws. On chips that
overlap draws (AMD) durations add up to far more than the frame, so everything is sorted by its wall-clock share: how much
later each piece makes the frame's work so far end. Then the passes in order (a pass ends with a resolve).
"""
import re
import sys
from collections import defaultdict

FRAME = re.compile(r'GPU timestamp trace: frame=(\d+) queries=(\d+)/(\d+) span_us=(\d+) intervals=(\d+)')
ITEM = re.compile(r'\[(\d+)\] (\S+) start=(-?\d+) end=(-?\d+) dur=(-?\d+) vs=(\w+) ps=(\w+) verts=(\d+)')
rows = int(sys.argv[2]) if len(sys.argv) > 2 else 15
phase = ''
frames = []
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    if 'phase: ' in line:
        phase = line.rsplit('phase: ', 1)[1].strip()
    elif 'Vulkan GPU profile' in line:
        print(phase, '|', line.split('over ')[1].strip()[:330])
    elif m := FRAME.search(line):
        frames.append((phase, m.groups(), []))
    elif frames and (m := ITEM.search(line)):
        frames[-1][2].append(m.groups())
for phase, (number, used, most, span, count), items in frames:
    print(f'\n{phase}: frame {number}, {int(span) / 1000:.2f} ms, {count} pieces of work (queries {used} of {most})')
    kinds, pairs = defaultdict(lambda: [0, 0, 0]), defaultdict(lambda: [0, 0, 0, 0])
    passes, frontier, resolving = [], 0, True
    for _, kind, start, end, duration, vs, ps, verts in items:
        share = max(0, int(end) - frontier)
        frontier = max(frontier, int(end))
        for entry in (kinds[kind], pairs[kind, vs, ps]):
            entry[0] += share
            entry[1] += int(duration)
            entry[2] += 1
        pairs[kind, vs, ps][3] += int(verts)
        now_resolving = kind.startswith(('Copy', 'Resolve'))
        if not passes or (resolving and not now_resolving):
            passes.append([0, 0, 0, defaultdict(int)])
        resolving = now_resolving
        passes[-1][0] += share
        if not now_resolving:
            passes[-1][1] += 1
            passes[-1][2] += int(verts)
        passes[-1][3][kind if kind != 'Main' else f'Main {ps[:4]}'] += share
    print('  share of the frame, durations added up, number')
    for kind, (us, long, n) in sorted(kinds.items(), key=lambda x: -x[1][0]):
        print(f'  {us / 1000:7.2f} ms {long / 1000:7.2f}  {n:4}x  {kind}')
    for (kind, vs, ps), (us, long, n, verts) in sorted(pairs.items(), key=lambda x: -x[1][0])[:rows]:
        print(f'    {us / 1000:6.2f} ms {long / 1000:6.2f}  {n:4}x  {kind:18} vs {vs} ps {ps}  {verts} vertices')
    print('  passes in order (0.15 ms and up)')
    for i, (us, n, verts, parts) in enumerate(passes):
        if us >= 150:
            top = ', '.join(f'{k} {v / 1000:.2f}' for k, v in sorted(parts.items(), key=lambda x: -x[1])[:5])
            print(f'    {i:3} {us / 1000:6.2f} ms  {n:4} draws {verts:7} vertices  {top}')
