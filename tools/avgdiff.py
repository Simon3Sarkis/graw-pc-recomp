"""Two settings compared through pictures that carry film grain: averages them and says where the averages differ.
python tools/avgdiff.py <snap folder> <prefix a> <prefix b> [out.png]
Takes every <prefix>*.bmp and .png. The yardstick is each side against itself (its even against its odd pictures): only a
difference between the sides that is clearly larger than that is one."""
import glob, sys
import numpy as np
from PIL import Image

folder, a, b = sys.argv[1:4]
def load(prefix):
    files = sorted(glob.glob(f'{folder}/{prefix}*.bmp') + glob.glob(f'{folder}/{prefix}*.png'))
    assert len(files) >= 4, f'{prefix}: {len(files)} pictures'
    return np.stack([np.asarray(Image.open(f).convert('RGB'), dtype=np.float32) for f in files])
A, B = load(a), load(b)
def report(name, x, y, n):
    d = np.abs(x - y).max(2)
    # 16x16 blocks: grain averages out, a wrong object doesn't.
    s = (x - y).mean(2)[:s_h, :s_w].reshape(s_h // 16, 16, s_w // 16, 16).mean((1, 3))
    by, bx = np.unravel_index(np.abs(s).argmax(), s.shape)
    print(f'{name:28} pixel: mean {d.mean():.3f} max {d.max():5.1f}  >4: {(d > 4).sum():6}   '
          f'block: mean {np.abs(s).mean():.3f} max {np.abs(s).max():.2f} at {bx * 16},{by * 16}   ({n} pictures a side)')
    return d
s_h, s_w = A.shape[1] // 16 * 16, A.shape[2] // 16 * 16
report(f'{a} against itself', A[::2].mean(0), A[1::2].mean(0), len(A) // 2)
report(f'{b} against itself', B[::2].mean(0), B[1::2].mean(0), len(B) // 2)
half = min(len(A), len(B)) // 2
report(f'{a} against {b}, half', A[::2][:half].mean(0), B[1::2][:half].mean(0), half)
d = report(f'{a} against {b}, all', A.mean(0), B.mean(0), min(len(A), len(B)))
if len(sys.argv) > 4:
    Image.fromarray(np.clip(d * 16, 0, 255).astype(np.uint8)).save(sys.argv[4])
