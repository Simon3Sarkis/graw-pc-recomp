"""Tile-end seams in scaled snaps: per snap, the rows at the ends of the console's render tiles.

usage: python tools/seam_rows.py <scale> <run> [<run>...]   (snaps in work/snaps/<run>)

GRAW 2 draws in 3 predicated tiles of 256, 256 and 208 guest rows. For each tile end t (guest 256, 512) it prints
the brightness of host rows t*s-2 .. t*s+1 divided by the mean of rows t*s-4 and t*s+3 (1.00 = no seam), and
whether row t*s equals row t*s+1 exactly (a row copied by the resolve fill). Only snaps of 3D scenes say much.
"""
import os
import sys

import numpy as np
from PIL import Image

s = int(sys.argv[1])
for run in sys.argv[2:]:
    d = f'work/snaps/{run}'
    for name in sorted(os.listdir(d)):
        if not name.endswith('.png'):
            continue
        a = np.asarray(Image.open(os.path.join(d, name)).convert('RGB'), dtype=np.float64).mean(axis=2)
        if a.shape[0] != 720 * s:
            continue
        out = []
        for t in (256, 512):
            r = t * s
            ref = (a[r - 4].mean() + a[r + 3].mean()) / 2 or 1
            ratios = ' '.join('%.3f' % (a[k].mean() / ref) for k in range(r - 2, r + 2))
            dup = 'dup' if np.array_equal(a[r], a[r + 1]) else '   '
            out.append(f'{t}: [{ratios}] {dup}')
        print(f'{run} {name:22s} ' + ' | '.join(out))
