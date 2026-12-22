"""Where a frame's GPU time goes, from vulkan_gpu_timestamp_per_draw traces: gpu_trace.py <log> [rows]

For each traced frame: the time per kind of work, and the most expensive shader pairs with their number of draws.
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
    kinds, pairs = defaultdict(lambda: [0, 0]), defaultdict(lambda: [0, 0, 0])
    for _, kind, start, end, duration, vs, ps, verts in items:
        for entry in (kinds[kind], pairs[kind, vs, ps]):
            entry[0] += int(duration)
            entry[1] += 1
        pairs[kind, vs, ps][2] += int(verts)
    for kind, (us, n) in sorted(kinds.items(), key=lambda x: -x[1][0]):
        print(f'  {us / 1000:7.2f} ms  {n:4}x  {kind}')
    for (kind, vs, ps), (us, n, verts) in sorted(pairs.items(), key=lambda x: -x[1][0])[:rows]:
        print(f'    {us / 1000:7.2f} ms  {n:4}x  {kind:18} vs {vs} ps {ps}  {verts} vertices')
