# Reads the "aim <tag>" markers and the aim matrix peeks of tests/input/camp_mouse_aim.txt from a run's log and prints
# how far each step turned the camera (NOTES 58). Usage: python tools/aim_check.py work/runs/<log> [degrees per count]
import math, re, struct, sys
per = float(sys.argv[2]) if len(sys.argv) > 2 else 0.022
want = {'right500': (500, 0), 'left500': (-500, 0), 'ones20': (20, 0), 'down300': (0, -300), 'up300': (0, 300),
        'aiming_right500': (500, 0), 'aiming_left500': (-500, 0), 'aiming_right2000': (2000, 0)}
tag, words, last = None, [], None
def done():
    global last
    if not tag or len(words) < 9: return
    x, y, z = struct.unpack('>3f', bytes.fromhex(''.join(words[6:9])))
    yaw, pitch = math.degrees(math.atan2(x, y)), math.degrees(math.asin(max(-1, min(1, z))))  # right is positive
    if last:
        dy = (yaw - last[0] + 180) % 360 - 180; dp = pitch - last[1]
        w = want.get(tag); text = f'  wanted {w[0]*per:8.3f} {w[1]*per:8.3f}' if w else ''
        print(f'{tag:18} right {dy:8.3f}  up {dp:8.3f}{text}')
    last = (yaw, pitch)
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    m = re.search(r'\baim (\w+)\s*$', line)
    if m and 'mouse aim' not in line: done(); tag, words = m.group(1), []; continue
    m = re.search(r'\[peek\] [0-9A-F]{8}:((?: [0-9A-F]{8}){1,8})', line)
    if m and tag: words += m.group(1).split()
done()
