"""Find the player's camera yaw / pitch floats in a running graw_campaign.exe (PLAN, input C). Read-only.
From GRAW 2's tools/yawscan.py (same scan); added here: yaw also fitted as an angle kept as a direction
(two neighbouring floats read as cos / sin, atan2) and as a wrapped angle (radians or degrees, unwrapped).

yawscan.py LOG [--out DIR] [--watch GUESTADDR ...]  (--watch: 0x400 bytes around the address at each snap)
Waits for LOG (a folder: its newest graw_campaign_*.log, e.g. out/build/win-amd64-relwithdebinfo/logs),
reads the guest memory base from its "Guest memory arena mapped" line and the pid from the process that writes it,
then reads the committed guest memory (virtual 4 GB view) each time the log shows "memsnap X" (tests/input/
camp_yaw_scan.txt, A..J). Every float that moved in the first two steps (look up, turn right) is followed through all
snaps; at the end each one's nine steps are fitted to the moves the script made (YAW, PITCH below: unit steps) and
the best fits are printed (relative error, size of one unit step, values A..J). With --out DIR: DIR/track.npz
(addresses, values) and DIR/candidates.txt.
Opens the process with PROCESS_VM_READ | PROCESS_QUERY_INFORMATION only; never writes."""
import ctypes, ctypes.wintypes as wt, glob, os, re, sys, time
import numpy as np

a = sys.argv[1:]
out = None
watch = []
while '--watch' in a:
    i = a.index('--watch'); watch.append(int(a[i + 1], 16)); del a[i:i + 2]
if '--out' in a:
    i = a.index('--out'); out = a[i + 1]; del a[i:i + 2]
target = a[0]
t0 = time.time()

def find_log():
    if os.path.isdir(target):
        fs = [f for f in glob.glob(os.path.join(target, 'graw_campaign_*.log')) if os.path.getmtime(f) >= t0 - 5]
        return max(fs, key=os.path.getmtime) if fs else None
    return target if os.path.exists(target) else None

log = None
while not log:
    log = find_log(); time.sleep(0.5)
print('log', log, flush=True)

class MBI(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_ulonglong), ('AllocationBase', ctypes.c_ulonglong),
                ('AllocationProtect', wt.DWORD), ('PartitionId', wt.WORD), ('RegionSize', ctypes.c_ulonglong),
                ('State', wt.DWORD), ('Protect', wt.DWORD), ('Type', wt.DWORD)]
k = ctypes.WinDLL('kernel32', use_last_error=True)
k.OpenProcess.restype = wt.HANDLE
k.VirtualQueryEx.argtypes = [wt.HANDLE, ctypes.c_ulonglong, ctypes.POINTER(MBI), ctypes.c_size_t]
k.ReadProcessMemory.argtypes = [wt.HANDLE, ctypes.c_ulonglong, ctypes.c_void_p, ctypes.c_size_t,
                                ctypes.POINTER(ctypes.c_size_t)]
READABLE = {0x02, 0x04, 0x08, 0x20, 0x40, 0x80}

def campaign_pids():
    import subprocess
    r = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq graw_campaign.exe', '/FO', 'CSV', '/NH'],
                       capture_output=True, text=True).stdout
    return [int(l.split('","')[1]) for l in r.splitlines() if l.startswith('"graw_campaign')]

base = pid = None
pos = 0
prev = None          # the last snap: {region guest offset: float array}
names = []

def read_snap(h):
    mbi = MBI(); addr = base; regions = {}
    while addr < base + 0x100000000:
        if not k.VirtualQueryEx(h, addr, ctypes.byref(mbi), ctypes.sizeof(mbi)): break
        size = mbi.RegionSize
        if mbi.State == 0x1000 and (mbi.Protect & 0xFF) in READABLE and not (mbi.Protect & 0x100):
            lo = max(addr, base); hi = min(addr + size, base + 0x100000000)
            buf = (ctypes.c_char * (hi - lo))(); got = ctypes.c_size_t()
            if k.ReadProcessMemory(h, lo, buf, hi - lo, ctypes.byref(got)) and got.value == hi - lo:
                regions[lo - base] = np.frombuffer(bytes(buf), dtype='>f4').astype(np.float32)
        addr += size
    return regions

YAW = np.array([0, 1, 0, 2, -1, 0, -2, 0, 0], float)     # expected steps A->B ... I->J (tests/input/camp_yaw_scan.txt)
PITCH = np.array([1, 0, 0, 0, 0, -1, 0, 1, 0], float)
track = {}       # region -> (float indices, [values per snap])

def moved(a, b):
    with np.errstate(invalid='ignore', over='ignore'):
        d = np.abs(b - a)
        return np.nonzero(np.isfinite(d) & (d > 0.005) & (d < 10.0) & (np.abs(a) < 1e5))[0]

def step(name, snap):
    n = len(names) - 1
    if n == 1:   # B: what moved looking up
        for ga, b in snap.items():
            a = prev.get(ga)
            if a is None or len(a) != len(b): continue
            idx = moved(a, b)
            if len(idx): track[ga] = [idx, [a[idx], b[idx]]]
        return
    if n == 2:   # C: and what moved turning right (it stood still A->B, so its A is its B)
        for ga in list(track):
            c = snap.get(ga)
            if c is None or len(c) != len(prev.get(ga, ())): del track[ga]
        for ga, c in snap.items():
            b = prev.get(ga)
            if b is None or len(b) != len(c): continue
            idx1, vals = track.get(ga, [np.zeros(0, np.int64), [np.zeros(0, np.float32)] * 2])
            new = np.setdiff1d(moved(b, c), idx1)
            if len(idx1) == 0 and len(new) == 0: continue
            allidx = np.concatenate([idx1, new])
            track[ga] = [allidx, [np.concatenate([vals[0], b[new]]), np.concatenate([vals[1], b[new]]), c[allidx]]]
        return
    for ga in list(track):
        idx, vals = track[ga]; arr = snap.get(ga)
        if arr is None or len(arr) <= idx.max(): del track[ga]; continue
        vals.append(arr[idx])

def count(): return sum(len(t[0]) for t in track.values())

while True:
    with open(log, 'r', encoding='utf-8', errors='replace') as f:
        f.seek(pos); chunk = f.read(); pos = f.tell()
    for line in chunk.splitlines():
        m = re.search(r'Guest memory arena mapped: virtual base 0x([0-9A-Fa-f]+)', line)
        if m:
            base = int(m.group(1), 16)
            pids = campaign_pids()
            pid = pids[-1] if pids else None
            print(f'base {base:X} pid {pid}', flush=True)
        m = re.search(r'input_script: .*: memsnap (\w+)', line)
        if m and pid:
            name = m.group(1); t = time.time()
            h = k.OpenProcess(0x410, False, pid)
            snap = read_snap(h); k.CloseHandle(h)
            names.append(name)
            for w in watch:
                for ga, arr in snap.items():
                    if ga <= w < ga + 4 * len(arr):
                        o = (w - ga) // 4; lo = max(0, o - 128); hi = min(len(arr), o + 128)
                        raw = arr[lo:hi].astype('>f4').view('>u4')
                        with open(os.path.join(out or '.', f'watch_{w:08X}_{name}.txt'), 'w') as f:
                            for j in range(0, hi - lo, 4):
                                f.write(f'{ga + 4 * (lo + j):08X} ' + ' '.join(f'{int(x):08X}' for x in raw[j:j + 4]) + '  ' +
                                        ' '.join(f'{float(x):12.5g}' for x in arr[lo + j:lo + j + 4]) + '\n')
            if prev is not None: step(name, snap)
            prev = snap
            mb = sum(r.nbytes for r in snap.values()) / 2**20
            print(f'snap {name}: {len(snap)} regions, {mb:.0f} MB in {time.time() - t:.1f} s; tracked {count()}', flush=True)
    if len(names) >= 10 or re.search(r'input_script: .*: quit', chunk):
        break
    time.sleep(0.05)

addrs = []; mats = []
for ga, (idx, vals) in track.items():
    if len(vals) != len(names): continue
    addrs.append(ga + 4 * idx.astype(np.int64)); mats.append(np.array(vals, np.float32))
addrs = np.concatenate(addrs); V = np.concatenate(mats, axis=1)          # snaps x floats
if out:
    os.makedirs(out, exist_ok=True)
    np.savez_compressed(os.path.join(out, 'track.npz'), addrs=addrs, values=V, names=np.array(names))
D = np.diff(V.astype(np.float64), axis=0)                                  # steps x floats
# Yaw kept as a wrapped angle (radians in [-pi, pi] or [0, 2pi], or degrees) or as a direction (cos, sin in two
# neighbouring floats): turn those into an unwrapped angle first, then fit as the rest.
extra_names = []; extra = []
with np.errstate(invalid='ignore'):
    fin = np.all(np.isfinite(V), axis=0)
    for period, lim in ((2 * np.pi, 2 * np.pi + 0.01), (360.0, 360.01)):
        sel = np.nonzero(fin & (np.abs(V).max(0) <= lim) & (np.abs(np.diff(V, axis=0)).max(0) > period / 4))[0]
        for i in sel:
            extra.append(np.unwrap(V[:, i].astype(np.float64), period=period)); extra_names.append(f'{int(addrs[i]):08X}w{int(period)}')
    o = np.argsort(addrs); A = addrs[o]; W = V[:, o].astype(np.float64)
    nb = np.nonzero(np.diff(A) == 4)[0]
    C = W[:, nb]; S = W[:, nb + 1]
    r = np.hypot(C, S)
    good = np.all(np.isfinite(r), axis=0) & (np.abs(r - 1).max(0) <= 0.02)
    for tag, cc, ss in (('cs', C, S), ('sc', S, C)):
        ang = np.unwrap(np.arctan2(ss[:, good], cc[:, good]), axis=0)
        keep = np.abs(np.diff(ang, axis=0)).max(0) >= 0.02
        for j, a in zip(nb[good][keep], ang[:, keep].T):
            extra.append(a); extra_names.append(f'{int(A[j]):08X}{tag}')
if extra:
    E = np.array(extra).T; DE = np.diff(E, axis=0); pat = YAW
    scale = (DE * pat[:, None]).sum(0) / (pat ** 2).sum()
    resid = DE - scale[None, :] * pat[:, None]
    err = np.sqrt((resid ** 2).sum(0)) / (np.abs(scale) * np.sqrt((pat ** 2).sum()) + 1e-12)
    order = np.argsort(err)[:40]
    print(f'yaw as an angle ({len(extra)} wrapped floats / direction pairs): best fits (relative error, unit step in radians or degrees, angle A..J)')
    for i in order:
        if err[i] > 0.5: break
        print(f'yawang {extra_names[i]} err {err[i]:.3f} step {scale[i]:+.4f}  ' + ' '.join(f'{x:.4f}' for x in E[:, i]))
lines = []
for kind, pat in (('yaw', YAW), ('pitch', PITCH)):
    zero = pat == 0
    with np.errstate(invalid='ignore', divide='ignore'):
        scale = (D * pat[:, None]).sum(0) / (pat ** 2).sum()                 # least-squares size of one unit step
        resid = D - scale[None, :] * pat[:, None]
        err = np.sqrt((resid ** 2).sum(0)) / (np.abs(scale) * np.sqrt((pat ** 2).sum()))
        ok = np.isfinite(err) & np.all(np.isfinite(V), axis=0) & (np.abs(scale) > 0.005)
    order = np.argsort(np.where(ok, err, np.inf))[:40]
    print(f'{kind}: best fits (relative error, unit step, values A..J)')
    for i in order:
        if not ok[i] or err[i] > 0.5: break
        row = f'{kind} {int(addrs[i]):08X} err {err[i]:.3f} step {scale[i]:+.4f}  ' + ' '.join(f'{x:.4f}' for x in V[:, i])
        lines.append(row); print(row)
if out:
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, 'candidates.txt'), 'w').write('\n'.join(lines) + '\n')

# Matching by pattern (GRAW yawscan1): the turn speeds up while the stick is held, so steps are not in proportion.
# A float that changed only on the move steps, each with the step's sign, and stayed put on the still steps.
for kind, pat in (('yaw', YAW), ('pitch', PITCH), ('-pitch', -PITCH)):
    with np.errstate(invalid='ignore'):
        fin = np.all(np.isfinite(D), axis=0)
        still = np.abs(D[pat == 0]).max(0)
        mv = (D[pat != 0] * np.sign(pat[pat != 0])[:, None]).min(0)
        idx = np.nonzero(fin & (still < 1e-4) & (mv > 1e-3))[0]
    print(f'{kind}: pattern matches ({len(idx)}; static image data 0x82xxxxxx first)')
    for i in sorted(idx, key=lambda i: (not (0x82000000 <= int(addrs[i]) < 0x83000000), int(addrs[i])))[:30]:
        print(f'{kind}pat {int(addrs[i]):08X}  ' + ' '.join(f'{x:.4f}' for x in V[:, i]))
