"""Offline shader mode: what a run built while playing (SDK vulkan_offline_pipelines).

usage: python tools/offline_check.py <run> [<run>...]   (logs work/runs/<run>*.log)
Prints the libraries prepared at start, the libraries made while playing by type, and for pixel shader
libraries the centre masks (interpolators sampled at the pixel centre, vulkan_offline_centroid_patterns).
"""
import glob, re, sys, collections

for run in sys.argv[1:]:
    types, masks, ms = collections.Counter(), collections.Counter(), 0.0
    prepared, first_use, waits = [], 0, 0
    for path in sorted(glob.glob(f'work/runs/{run}.log') + glob.glob(f'work/runs/{run}_*.log')):
        for line in open(path, encoding='utf8', errors='replace'):
            m = re.search(r'\[offline\] Prepared (\d+) pipeline libraries for (\d+) stored shaders on \d+ threads in (\d+) ms', line)
            if m: prepared.append(f'{m[1]} libs / {m[2]} shaders in {m[3]} ms')
            m = re.search(r'\[offline\] (\w[\w ]*?) library made while playing in ([\d.]+) ms .*ps [0-9A-F]+/([0-9A-F]{16})', line)
            if m:
                types[m[1]] += 1
                if m[1] in ('fragment shader', 'pre-rasterization'):
                    ms += float(m[2])
                if m[1] == 'fragment shader':
                    mod = int(m[3], 16) & 0xFFFFFFFF
                    mask, centroid = mod & 0xFFFF, mod >> 16
                    masks[f'{mask & ~centroid & 0xFFFF:X}'] += 1
            if '[first use]' in line: first_use += 1
            if '[offline] Waited' in line or 'before the background reached it' in line: waits += 1
    print(f'{run}: prepared {prepared}; made while playing {dict(types)} ({ms:.0f} ms of shader compiles); '
          f'centre masks {dict(masks)}; [first use] {first_use}; waits {waits}')
