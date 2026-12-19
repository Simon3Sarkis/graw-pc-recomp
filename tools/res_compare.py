"""Same-spot comparison of scaled snaps against a 1x run.

usage: python tools/res_compare.py <run_1x> <run> [<run>...]   (snaps in work/snaps/<run>)

For each snap name both runs have, the scaled snap is box-filtered down to 1280x720 and compared with the 1x snap:
mean brightness of each (and their ratio), and the mean absolute difference over a 4x4 grid of regions (worst
region printed). Walks repeat only to ~0.3 brightness, so look for a steady ratio or one region far off.
"""
import os
import sys

import numpy as np
from PIL import Image


def load(path):
    a = np.asarray(Image.open(path).convert('RGB'), dtype=np.float64)
    h, w = a.shape[:2]
    s = h // 720
    if s > 1:
        a = a[:720 * s, :1280 * s].reshape(720, s, 1280, s, 3).mean(axis=(1, 3))
    return a, s


base = sys.argv[1]
for run in sys.argv[2:]:
    ratios = []
    for name in sorted(os.listdir(f'work/snaps/{run}')):
        p0 = f'work/snaps/{base}/{name}'
        if not name.endswith('.png') or not os.path.exists(p0):
            continue
        a0, _ = load(p0)
        a1, s = load(f'work/snaps/{run}/{name}')
        m0, m1 = a0.mean(), a1.mean()
        ratios.append(m1 / m0)
        d = np.abs(a1 - a0).mean(axis=2)
        regions = d.reshape(4, 180, 4, 320).mean(axis=(1, 3))
        r, c = np.unravel_index(regions.argmax(), regions.shape)
        print(f'{run} x{s} {name:10s} mean {m0:6.1f} -> {m1:6.1f} ({m1 / m0:.3f})  diff {d.mean():5.1f}, '
              f'worst region r{r}c{c} {regions.max():5.1f}')
    if ratios:
        print(f'{run}: brightness ratio median {np.median(ratios):.3f} over {len(ratios)} snaps')
