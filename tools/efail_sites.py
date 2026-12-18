"""Functions in the call tree of <root> that build an HRESULT constant (default E_FAIL 0x80004005),
with their depth. efail_sites.py <generated_dir> <sub_ADDR> [depth] [ori_value]"""
import glob, re, sys
gen, root = sys.argv[1], sys.argv[2]
depth = int(sys.argv[3]) if len(sys.argv) > 3 else 8
val = sys.argv[4] if len(sys.argv) > 4 else '16389'
bodies = {}
for f in glob.glob(gen + '/*_recomp.*.cpp'):
    name = None; buf = []
    for line in open(f, encoding='utf-8', errors='replace'):
        m = re.match(r'(?:DEFINE_REX_FUNC|REX_FUNC|PPC_FUNC_IMPL)\((?:__imp__)?(sub_[0-9A-F]+)\)', line)
        if m: name = m.group(1); buf = []; continue
        if name:
            if line.startswith('}'): bodies[name] = ''.join(buf); name = None
            else: buf.append(line)
print(len(bodies), 'bodies', file=sys.stderr)
seen = {root: 0}; frontier = [root]
for d in range(1, depth + 1):
    nxt = []
    for fn in frontier:
        for c in re.findall(r'(sub_[0-9A-F]{8})\(ctx, base\)', bodies.get(fn, '')):
            if c not in seen: seen[c] = d; nxt.append(c)
    frontier = nxt
print(len(seen), 'functions in tree', file=sys.stderr)
for fn, d in sorted(seen.items(), key=lambda x: x[1]):
    b = bodies.get(fn, '')
    n = len(re.findall(r'// ori r\d+,r\d+,' + val + r'\b', b))
    if n: print(d, fn, n)
