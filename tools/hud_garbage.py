"""Cyan HUD-frame garbage score of snaps (NOTES 26): share (%) of the screen border's pixels that are bright
cyan (the 4x4-block noise; the clean HUD frame is a thin line). Clean runs score under 1.

  python tools/hud_garbage.py work/snaps/<run> [more runs...]    (uses the w0NN snaps from 40 s on)
"""
import glob
import os
import sys

import numpy as np
from PIL import Image


def score(path):
    a = np.asarray(Image.open(path).convert('RGB').resize((1280, 720), Image.BOX)).astype(int)
    border = np.ones(a.shape[:2], bool)
    border[60:-60, 60:-60] = False
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    cyan = (b > 150) & (g > 150) & (r < 140)
    return 100.0 * (cyan & border).sum() / border.sum()


for run in sys.argv[1:]:
    snaps = sorted(p for p in glob.glob(os.path.join(run, 'w0*.png')) if int(os.path.basename(p)[1:4]) >= 40)
    scores = [score(p) for p in snaps]
    print(f"{os.path.basename(run.rstrip('/'))}: {'garbled' if scores and max(scores) > 5 else 'clean'} "
          f"(max {max(scores) if scores else 0:.1f} over {len(scores)} snaps)")
