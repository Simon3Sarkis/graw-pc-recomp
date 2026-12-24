"""GRAW's turn on the Steam Deck: runs one after another while _shared/locks/deck.lock is ours (after the Forza 3 port's turn.py).
    python tools/deck/turn.py list
    python tools/deck/turn.py take HH:MM            takes deck.lock (only if nobody has it) until HH:MM; no run starts that would end later
    python tools/deck/turn.py push DIST NEW OLD    a new package from dist/DIST as a folder of our own, with OLD's shader store and game files
    python tools/deck/turn.py copy OLD NEW          on the Deck: a folder of our own beside package OLD (its programs, a copy of its shader store, a link to
                                                    its game files, the settings file from dist/graw-deck-linux). OLD isn't changed.
    python tools/deck/turn.py guard NEW             tries the stop once: starts the game and then a harmless program called reaper (Steam's starter)
    python tools/deck/turn.py run NEW RUN...
    python tools/deck/turn.py free                  gives the Deck back
Before each run: the lock is ours, nobody plays (no game started from Steam), battery over 25 %, 30 s of rest. No vibration, no sound, no change of a Deck setting.
Exit: 0 = all ran to their end, 1 = one didn't, 3 = stopped (lock, somebody plays, battery, time, no answer)."""
import hashlib, os, re, subprocess, sys, time
from datetime import datetime, timedelta
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
LOCK = ROOT.parent / '_shared/locks/deck.lock'
DECK, BASH = 'steamdeck', r'C:\Program Files\Git\bin\bash.exe'
SSH = ['-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', '-o', 'ServerAliveInterval=5', '-o', 'ServerAliveCountMax=3']
TIMES = ['--debug_log_frame_timing=1000000', '--log_flush_interval=1']
ON, OFF = '--vulkan_merge_bands=true', '--vulkan_merge_bands=false'
BANDS = ['--debug_log_bands=1000000']
# name: script, flags, minutes, what it decides; cold = an empty shader store and no driver cache
RUNS = {
    'w_warm': ('camp_sweep2', [ON], 5, 'warm-up, not counted: fills the shader store for the streets of the pairs'),
    'w_off1': ('camp_sweep2', [OFF], 5, 'walk through the streets, bands drawn three times'),
    'w_on2': ('camp_sweep2', [ON], 5, 'the same with merged bands'),
    'w_on3': ('camp_sweep2', [ON], 5, 'the same with merged bands'),
    'w_off2': ('camp_sweep2', [OFF], 5, 'the same, three times again'),
    'play_a': ('deck_play_a', [], 6, 'off / on / on / off in one run, standing and walking'),
    'play_b': ('deck_play_b', [], 6, 'on / off / off / on in one run, standing and walking'),
    'tour_1': ('deck_tour', [ON, *BANDS], 6, 'every kind of view with merged bands on and off; scenes not merged'),
    'tour_2': ('deck_tour2', [ON, *BANDS], 7, 'long walk with merged bands; scenes not merged'),
    'miss_1': ('deck_mission', [ON, *BANDS], 7, 'the first mission after Training: scenes not merged, pictures, watts on and off'),
    'miss_2': ('deck_mission', [ON, *BANDS], 7, 'the same again'),
    'flight': ('camp_flight', [OFF], 5, 'the dark block in the sky of the first mission: one of our own drawing switches?'),
    # The material hook (NOTES 69), needs the build of 2026-12-24 or later: off / on in one package, each with an empty store. The mission first: its flight comes before any blind walking.
    'mh_off1': ('deck_mission', [OFF, '--graw_prepare_material_shaders=false'], 13, "a first start of the first mission without the hook", 'cold'),
    'mh_on1': ('deck_mission', [OFF, '--graw_prepare_material_shaders=true'], 13, 'the same with it', 'cold'),
    'mh_on2': ('deck_mission', [OFF, '--graw_prepare_material_shaders=true'], 13, 'the same with it', 'cold'),
    'mh_off2': ('deck_mission', [OFF, '--graw_prepare_material_shaders=false'], 13, 'the same without it', 'cold'),
    'cold_d1': ('camp_sweep2', [OFF], 12, 'first start: freezes by shaders built in play (the side before the fix)', 'cold'),
    'cold_d2': ('camp_sweep2', [OFF], 12, 'the same again', 'cold'),
}


def ssh(cmd, **k):
    return subprocess.run(['ssh', *SSH, DECK, cmd], capture_output=True, text=True, **k)


def scp(*what):
    subprocess.run(['scp', '-q', *SSH, *what], cwd=ROOT, check=True)


def stop(why):
    print(f'{time.strftime("%H:%M:%S")} stopped: {why}', flush=True)
    sys.exit(3)


def end_time():
    """until when the lock is ours; None = it isn't"""
    try:
        m = re.match(r'GRAW turn .*until (\d{4}-\d\d-\d\d \d\d:\d\d)', LOCK.read_text(errors='replace'))
    except OSError:
        return None
    return datetime.strptime(m[1], '%Y-%m-%d %H:%M') if m else None


def ready(minutes=0):
    end = end_time()
    if not end:
        stop("deck.lock isn't ours")
    if datetime.now() + timedelta(minutes=minutes) > end:
        stop(f'{minutes} minutes more would go beyond {end:%H:%M}')
    p = ssh('cat /sys/class/power_supply/BAT1/capacity /sys/class/power_supply/BAT1/status; ps -eo comm= | '
            'grep -E "^(reaper|[Tt]wisted|SuperOdyssey|fifastreet|forza3|topspin|knights|graw)" | sort -u')
    s = p.stdout.splitlines()
    if len(s) < 2 or not s[0].isdigit():
        stop("the Deck doesn't answer: " + p.stderr[-200:])
    if len(s) > 2:
        stop('something runs on the Deck: ' + ' '.join(s[2:]))
    if int(s[0]) <= 25:
        stop(f'battery {s[0]} %')
    return f'battery {s[0]} % {s[1]}'


def take(until):
    now = datetime.now()
    end = datetime.strptime(f'{now:%Y-%m-%d} {until}', '%Y-%m-%d %H:%M')
    end += timedelta(days=end < now)
    try:
        with open(LOCK, 'x', encoding='utf-8', newline='\n') as f:
            f.write(f'GRAW turn since {now:%Y-%m-%d %H:%M} until {end:%Y-%m-%d %H:%M}; ask session "GRAW (Xbox 360) PC port" or the coordinator.\n')
    except FileExistsError:
        stop('somebody has the Deck: ' + LOCK.read_text(errors='replace')[:200])
    print(f'the Deck is ours until {end:%H:%M}; {ready()}')


def copy(old, new):
    print(ready())
    dist = ROOT / 'dist/graw-deck-linux'
    code = ['graw', 'graw_campaign', 'graw_mp', *sorted(f.name for f in dist.glob('*.so'))]
    o, n = f'Projects/{old}', f'Projects/{new}'
    if ssh(f'[ -e {n} ]').returncode == 0:
        stop(f'{n} is on the Deck already')
    p = ssh(f'set -e; mkdir {n}; cd {n}; cp ../{old}/{{{",".join(code)}}} .; mkdir runs snaps logs; mkdir -p tests/input tools/deck; '
            f'ln -s ../{old}/game game; [ ! -d ../{old}/cache ] || cp -r ../{old}/cache cache; chmod +x graw graw_campaign graw_mp; '
            f'sha256sum {" ".join(code)}; du -sh cache; df -h . | tail -1; ls game | head -3', timeout=600)
    if p.returncode:
        stop('copy: ' + p.stderr[-400:])
    got = dict(reversed(l.split()) for l in p.stdout.splitlines()[:len(code)])
    for f in code:
        same = got.get(f) == hashlib.sha256((dist / f).read_bytes()).hexdigest()
        print(f'{f}: {"the build in dist/graw-deck-linux" if same else "ANOTHER BUILD than dist/graw-deck-linux"}')
    scp(*[f'dist/graw-deck-linux/{f}' for f in ('graw.toml', 'graw_campaign.toml', 'graw_mp.toml', 'portable.txt')], f'{DECK}:{n}/')
    print('\n'.join(p.stdout.splitlines()[len(code):]))


def push(dist, new, old):
    """like copy, but the programs come from the PC and are checked there"""
    print(ready())
    d, o, n = ROOT / 'dist' / dist, f'Projects/{old}', f'Projects/{new}'
    code = ['graw', 'graw_campaign', 'graw_mp', *sorted(f.name for f in d.glob('*.so'))]
    if ssh(f'[ -e {n} ]').returncode == 0:
        stop(f'{n} is on the Deck already')
    ssh(f'mkdir -p {n}.new/runs {n}.new/snaps {n}.new/logs {n}.new/tests/input {n}.new/tools/deck', check=True)
    scp(*[f'dist/{dist}/{f}' for f in code + ['graw.toml', 'graw_campaign.toml', 'graw_mp.toml', 'portable.txt']], f'{DECK}:{n}.new/')
    p = ssh(f'set -e; cd {n}.new; ln -s "$(readlink -f ../{old}/game)" game; cp -r ../{old}/cache cache; chmod +x graw graw_campaign graw_mp; sha256sum {" ".join(code)}', timeout=600)
    got = dict(reversed(l.split()) for l in p.stdout.splitlines())
    if p.returncode or any(got.get(f) != hashlib.sha256((d / f).read_bytes()).hexdigest() for f in code):
        stop(f'the copy of {dist} differs: {p.stderr[-300:]}')
    ssh(f'mv {n}.new {n}', check=True)
    print(f'{dist} is on the Deck as {n}')


def pictures(name):
    from PIL import Image
    d = ROOT / 'work/snaps' / name
    for f in d.glob('*.bmp'):
        Image.open(f).convert('RGB').save(f.with_suffix('.png'))
        f.unlink()
    fs = sorted(d.glob('*.png'), key=lambda f: f.stat().st_mtime)
    fs = [f for f in fs if f.name != 'sheet.png']
    if fs:
        w, h, c = 480, 270, 4
        s = Image.new('RGB', (w * c, h * ((len(fs) + c - 1) // c)))
        for i, f in enumerate(fs):
            s.paste(Image.open(f).resize((w, h)), (i % c * w, i // c * h))
        s.save(d / 'sheet.png')
    return len(fs)


def one(folder, name):
    script, flags, minutes, says, *cold = RUNS[name]
    if (ROOT / f'work/runs/{name}.log').exists():
        print(f'{name}: name already used, not run')
        return False
    ready(minutes)
    n = f'Projects/{folder}'
    if ssh(f'[ -x {n}/graw_campaign ]').returncode:
        stop(f'{n} is not on the Deck')
    scp(*[f'tools/deck/{f.name}' for f in (ROOT / 'tools/deck').glob('*.sh')], f'{DECK}:{n}/tools/deck/')
    scp(f'tests/input/{script}.txt', f'{DECK}:{n}/tests/input/')
    ssh(f"chmod +x {n}/tools/deck/*.sh; sed -i 's/\\r$//' {n}/tools/deck/*.sh {n}/tests/input/{script}.txt; sleep 30", check=True)
    print(f'{time.strftime("%H:%M:%S")} {name} ({ready(minutes)}): {says}', flush=True)
    env = dict(os.environ, MSYS_NO_PATHCONV='1', DECK=DECK, DEST=n, WAIT_TRIES='1', MON_S='2', LIMIT=str(60 * minutes + 60))
    if cold:
        env['COLD'] = '1'
    out = ROOT / f'work/runs/{name}.out'
    with open(out, 'w', encoding='utf-8') as f:
        p = subprocess.Popen([BASH, 'tools/deck/remote_run.sh', 'graw_campaign', name, f'tests/input/{script}.txt', *TIMES, *flags,
                              '--audio_mute=true', '--log_max_file_size_mb=1024'], cwd=ROOT, env=env, stdout=f, stderr=subprocess.STDOUT)
        while p.poll() is None:
            time.sleep(2)
            if not end_time():
                ssh(f'systemctl --user stop graw-{name}')
                stop(f"{name}: deck.lock isn't ours any more, run ended")
    t = out.read_text(encoding='utf-8', errors='replace')
    log = ROOT / f'work/runs/{name}.log'
    s = log.read_text(encoding='utf-8', errors='replace') if log.exists() else ''
    bad = re.findall(r'.*(?:OVERLAP|IN USE|still running|stayed busy|another game).*', t)[:3]
    bad += [] if 'exit 0 after' in t else ['the program did not end with exit 0']
    bad += re.findall(r'input_script: .*(?:unknown command|needs|must be).*|.*\[critical\].*', s)[:3]
    bad += [] if re.search(r'input_script: .*quit', s) else ['the script did not reach its end']
    print(f'{time.strftime("%H:%M:%S")} {name}: ' + ('ran to its end' if not bad else 'NO RESULT: ' + ' | '.join(bad)) + f', {pictures(name)} pictures', flush=True)
    if s:
        subprocess.run([sys.executable, 'tools/deck/walk_stats.py', name], cwd=ROOT)
        m = re.findall(r'merged (\d+) scenes, skipped (\d+) draws(?: \(\d+ unread\))?, failed (\d+)(.*)', s)
        if m:
            print(f'    bands: {m[-1][0]} scenes merged, {m[-1][1]} draws skipped, {m[-1][2]} fell back{m[-1][3]}')
    if bad and s:
        log.replace(log.with_name(f'{name}.failed-{time.strftime("%H%M%S")}.log'))
    if 'IN USE' in t:
        stop('somebody uses the Deck')
    return not bad


def guard(folder):
    """The stand-in must be a user service: SteamOS ends whatever an SSH connection leaves behind (found by the Forza 3 port)."""
    ready(3)
    n = f'Projects/{folder}'
    scp(*[f'tools/deck/{f.name}' for f in (ROOT / 'tools/deck').glob('*.sh')], f'{DECK}:{n}/tools/deck/')
    scp('tests/input/deck_walk.txt', f'{DECK}:{n}/tests/input/')
    p = ssh(f"""cd {n}; sed -i 's/\\r$//' tools/deck/*.sh tests/input/deck_walk.txt; rm -rf userdata-guard; mkdir -p /tmp/grawguard runs
printf '#!/bin/bash\\nsleep 25\\n' > /tmp/grawguard/reaper; chmod +x /tmp/grawguard/reaper
systemd-run --user --collect --unit=graw-guard -p RuntimeMaxSec=120 -p TimeoutStopSec=10 --working-directory=$HOME/{n} -E DISPLAY=:0 -E XDG_RUNTIME_DIR=/run/user/$(id -u) bash -c 'bash tools/deck/run_native.sh graw_campaign guard tests/input/deck_walk.txt --audio_mute=true > runs/guard.out 2>&1' 2>/dev/null
for i in $(seq 30); do pgrep -x graw_campaign > /dev/null && break; sleep 1; done; sleep 8
pgrep -x graw_campaign > /dev/null && echo "game runs"
systemd-run --user --collect --unit=graw-reaper /tmp/grawguard/reaper 2>/dev/null; sleep 1; ps -eo comm= | grep -qx reaper && echo "stand-in runs"
for i in $(seq 20); do pgrep -x graw_campaign > /dev/null || {{ echo "game ended after $i s"; break; }}; sleep 1; done
systemctl --user stop graw-reaper graw-guard 2>/dev/null; rm -rf /tmp/grawguard userdata-guard; cat runs/guard.out""")
    print(p.stdout + p.stderr)
    ok = all(x in p.stdout for x in ('game runs', 'stand-in runs', 'game ended after'))
    print('the stop works' if ok else 'THE STOP DOES NOT WORK')
    return 0 if ok else 1


def main():
    a = sys.argv[1:]
    if a == ['list']:
        for n, r in RUNS.items():
            print(f'{n:8} {r[2]:2} min  {r[0]:12} {" ".join(r[1]):60} {r[3]}')
    elif a[:1] == ['take'] and len(a) == 2:
        take(a[1])
    elif a[:1] == ['push'] and len(a) == 4:
        push(*a[1:])
    elif a[:1] == ['copy'] and len(a) == 3:
        copy(*a[1:])
    elif a[:1] == ['run'] and len(a) > 2 and all(n in RUNS for n in a[2:]):
        return 0 if all([one(a[1], n) for n in a[2:]]) else 1
    elif a[:1] == ['guard'] and len(a) == 2:
        return guard(a[1])
    elif a == ['free']:
        if not end_time():
            stop("deck.lock isn't ours")
        LOCK.unlink()
        print('deck.lock deleted')
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main())
