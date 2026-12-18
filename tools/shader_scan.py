"""Count Xbox 360 shader containers in the game's files (Stage B shader prep: what can be built offline).

Containers start with 0x102A11 0x (newer XDKs) or 0x102A0E 0x (GRAW's Nov 2005 XDK); low bit 1 = vertex,
0 = pixel. Prints counts per file; with --cache <dir>, also how many shaders of our shader cache
(<title>.xsh) appear in the files unchanged. Reads the player's files; writes nothing.
Usage: python tools/shader_scan.py game [--cache work/cache]
"""
import glob, os, re, struct, sys
import xxhash

TITLE = '555307D5'
MAGIC = re.compile(rb'\x10\x2a[\x0e\x11][\x00\x01]', re.S)


def containers(d):
    out = []
    for m in MAGIC.finditer(d):
        c = m.start()
        if c + 28 > len(d):
            continue
        flags, vsize, psize, _, _, _, so = struct.unpack('>7I', d[c:c + 28])
        if d[c + 2] == 0x0E:
            # Nov 2005 XDK: the microcode is the psize bytes right after the vsize-byte header.
            if 0x24 <= vsize < 0x10000 and 0 < psize < 0x100000 and psize % 4 == 0 and c + vsize + psize <= len(d):
                out.append((c + vsize, 0 if flags & 1 else 1, d[c + vsize:c + vsize + psize]))
            continue
        if not (0x24 <= so < vsize < 0x100000) or c + vsize + psize > len(d) or c + so + 8 > len(d):
            continue
        po, size = struct.unpack('>2I', d[c + so:c + so + 8])
        if size == 0 or size % 4 or po + size > psize:
            continue
        o = c + vsize + po
        out.append((o, 0 if flags & 1 else 1, d[o:o + size]))
    return out


def cache_shaders(folder):
    shaders = {}
    for p in glob.glob(os.path.join(folder, '**', f'{TITLE}.xsh'), recursive=True):
        d = open(p, 'rb').read()
        q = 8
        while q + 12 <= len(d):
            h, w = struct.unpack('<QI', d[q:q + 12])
            n = w & 0x7FFFFFFF
            if q + 12 + n * 4 > len(d):
                break
            shaders[h] = (w >> 31, d[q + 12:q + 12 + n * 4])
            q += 12 + n * 4
    return shaders


def main():
    root = sys.argv[1]
    cache = sys.argv[sys.argv.index('--cache') + 1] if '--cache' in sys.argv else None
    found = {}
    for p in sorted(glob.glob(os.path.join(root, '**', '*'), recursive=True)):
        if not os.path.isfile(p) or os.path.getsize(p) > 64 << 20 and not p.endswith('.big'):
            continue
        if os.path.getsize(p) > 64 << 20:
            continue  # Yeti.big: scanned separately if needed
        d = open(p, 'rb').read()
        c = containers(d)
        if c:
            print(f'{len(c):6d} ({sum(1 for x in c if x[1] == 0)} vertex) {os.path.relpath(p, root)}')
            for o, t, u in c:
                found.setdefault((t, xxhash.xxh64(u).intdigest()), os.path.relpath(p, root))
    print('distinct shaders in files:', len(found))
    if cache:
        s = cache_shaders(cache)
        hit = {h for h, (t, u) in s.items() if (t, xxhash.xxh64(u).intdigest()) in found}
        print(f'cache: {len(s)} shaders ({sum(1 for t, _ in s.values() if t == 0)} vertex), '
              f'{len(hit)} found unchanged in the files')


if __name__ == '__main__':
    main()
