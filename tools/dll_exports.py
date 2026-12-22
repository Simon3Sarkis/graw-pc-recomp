"""Which exported function the samples inside a system DLL fall in (nearest export below the address).
dll_exports.py <samples json in work/> <thread id> [dll name part, default ntdll]. Samples: tools/sample_threads.py --raw."""
import bisect, collections, json, struct, sys
j = json.load(open('work/' + sys.argv[1])); tid = sys.argv[2]; want = (sys.argv[3] if len(sys.argv) > 3 else 'ntdll').lower()
total = sum(j['threads'][tid].values()); out = collections.Counter()
def exports(path):
    d = open(path, 'rb').read(); u32 = lambda o: struct.unpack_from('<I', d, o)[0]; u16 = lambda o: struct.unpack_from('<H', d, o)[0]
    pe = u32(0x3C); n = u16(pe + 6); opt = pe + 24; sec = opt + u16(pe + 20)
    secs = [(u32(sec + 40*i + 12), max(u32(sec + 40*i + 8), u32(sec + 40*i + 16)), u32(sec + 40*i + 20)) for i in range(n)]
    off = lambda r: next(r - v + p for v, s, p in secs if v <= r < v + s)
    e = off(u32(opt + 112)); cnt = u32(e + 24); f, nm, o = off(u32(e + 28)), off(u32(e + 32)), off(u32(e + 36)); r = []
    for i in range(cnt):
        s = off(u32(nm + 4*i)); r.append((u32(f + 4*u16(o + 2*i)), d[s:d.index(0, s)].decode()))
    return sorted(r)
for base, (path, size) in j['modules'].items():
    if want not in path.lower(): continue
    ex = exports(path); keys = [a for a, _ in ex]; b = int(base)
    for rip, k in j['threads'][tid].items():
        r = int(rip) - b
        if 0 <= r < size: out[ex[max(0, bisect.bisect_right(keys, r) - 1)][1]] += k
for n, k in out.most_common(14): print(f'{100*k/total:5.1f}%  {n}')
