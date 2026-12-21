"""Map samples from sample_threads.py (work/samples_raw.json) to guest code blocks.

hot_blocks.py [--tid N] [--top 30]: symbolizes each sampled host address in graw_campaign*.exe/dll with
line info, opens the generated .cpp line and walks back to the nearest `loc_XXXXXXXX:` label or function
start, so hot loops show up as guest addresses (give those to ppcdis.py).
"""
import argparse, collections, json, os, re, subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LLVM = r'C:\\Program Files\\LLVM\\bin\\llvm-symbolizer.exe'.replace('\\\\', '\\')
LABEL = re.compile(r'^\s*loc_([0-9A-Fa-f]{8}):|DEFINE_REX_FUNC\(sub_([0-9A-Fa-f]{8})\)')

_files = {}
def lines_of(path):
    if path not in _files:
        try:
            _files[path] = open(path, encoding='utf-8', errors='replace').read().split('\n')
        except OSError:
            _files[path] = None
    return _files[path]

def block_at(path, line):
    ls = lines_of(path)
    if not ls:
        return None
    for i in range(min(line, len(ls)) - 1, -1, -1):
        m = LABEL.search(ls[i])
        if m:
            return ('loc_' + m.group(1)) if m.group(1) else ('sub_' + m.group(2))
    return None

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--tid'); ap.add_argument('--top', type=int, default=30)
    a = ap.parse_args()
    d = json.load(open(os.path.join(ROOT, 'work', 'samples_raw.json')))
    mods = {int(b): v for b, v in d['modules'].items()}
    bases = sorted(mods)
    for tid, c in d['threads'].items():
        if a.tid and tid != a.tid:
            continue
        total = sum(c.values())
        per_mod = collections.defaultdict(list)
        for rip, k in c.items():
            rip = int(rip); base = max((b for b in bases if b <= rip), default=None)
            if base is None or rip >= base + mods[base][1]:
                continue
            if 'graw2' in os.path.basename(mods[base][0]).lower():
                per_mod[base].append((rip - base, k))
        blocks = collections.Counter()
        for base, items in per_mod.items():
            out = subprocess.run([LLVM, f'--obj={mods[base][0]}', '--relative-address', '--no-inlines'],
                                 input=''.join(f'0x{o:x}\n' for o, _ in items), capture_output=True,
                                 text=True).stdout
            recs = [r for r in out.split('\n\n') if r.strip()]
            for (o, k), r in zip(items, recs):
                parts = r.strip().split('\n')
                loc = parts[1] if len(parts) > 1 else ''
                m = re.match(r'(.*):(\d+):\d+$', loc)
                b = block_at(m.group(1), int(m.group(2))) if m else None
                blocks[f'{parts[0]} {b or "?"}'] += k
        print(f'thread {tid}: {total} samples')
        for name, k in blocks.most_common(a.top):
            print(f'  {100.0 * k / total:5.1f}%  {name}')

if __name__ == '__main__':
    main()
