"""Turn a debug_audio_dump_raw file into WAV files: raw2wav.py <dump.raw> <out_prefix> [channels] [rate]

The dump holds every guest audio frame as submitted: 256 samples per channel, channels one after
the other (FL FR FC LFE SL SR for 6), big-endian float. Writes <out_prefix>_6ch.wav (as made, float)
and <out_prefix>_stereo.wav (16-bit fold-down: centre and surrounds at -3 dB, LFE dropped,
normalised only if it would clip). Gaps where the game submitted nothing are not in the file.
"""
import sys

import numpy as np
from scipy.io import wavfile

SAMPLES = 256


def main():
    src, prefix = sys.argv[1], sys.argv[2]
    ch = int(sys.argv[3]) if len(sys.argv) > 3 else 6
    rate = int(sys.argv[4]) if len(sys.argv) > 4 else 48000
    raw = np.fromfile(src, dtype='>f4')
    frames = len(raw) // (SAMPLES * ch)
    x = raw[:frames * SAMPLES * ch].reshape(frames, ch, SAMPLES).transpose(0, 2, 1).reshape(-1, ch)
    x = x.astype(np.float32)
    wavfile.write(prefix + f'_{ch}ch.wav', rate, x)
    if ch == 6:
        g = 10 ** (-3 / 20)
        left = x[:, 0] + g * x[:, 2] + g * x[:, 4]
        right = x[:, 1] + g * x[:, 2] + g * x[:, 5]
    else:
        left, right = x[:, 0], x[:, 1 % ch]
    st = np.stack([left, right], axis=1)
    peak = float(np.abs(st).max()) if len(st) else 0.0
    if peak > 1.0:
        st /= peak
    wavfile.write(prefix + '_stereo.wav', rate, (st * 32767).astype(np.int16))
    per_ch = np.sqrt((x.astype(np.float64) ** 2).mean(axis=0)) if len(x) else []
    print(f'{frames} frames, {frames * SAMPLES / rate:.1f} s, peak {peak:.3f}, '
          f'RMS per channel {[round(float(v), 4) for v in per_ch]}')


if __name__ == '__main__':
    main()
