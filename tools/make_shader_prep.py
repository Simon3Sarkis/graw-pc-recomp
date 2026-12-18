"""Generate src/graw_shader_prep.inc: how the port builds every shader and pipeline before the game first
draws with it, from the player's own game files (after Top Spin 3's tools/make_shader_prep.py).

GRAW's campaign loads precompiled shaders from NewYetiShadersX360.sdf (Nov 2005 XDK containers); the front
end and multiplayer compile every shader they draw from HLSL while running (NOTES boot 27-28). A new
player's shader cache is empty, so without help each one is translated and its pipeline built at its first
draw (held-back frames).

This tool reads test runs (each with its own --cache_root, and --graw_shader_dump for the programs that
compile) and the player's .sdf, and writes the recipe:

- for each shader in the runs' caches: the offset of its microcode in the .sdf (or none: compiled while
  the game runs, handed over by the compile hooks), the words D3D rewrites before the GPU sees it (vertex
  fetch instructions, set from each mesh's vertex layout), the hashes of both;
- every pipeline description the runs recorded (render states and shader hashes), in first-use order.

At start (src/graw_shader_prep.cpp) the port rebuilds the missing .sdf shaders from the player's file into
the cache, checks each against its hash and adds the pipelines; the SDK builds them before the game starts.
No microcode or game file goes into the output.

Usage: python tools/make_shader_prep.py <game folder> <run>...
A <run> is "<cache folder>" or "<cache folder>=<shader dump>"; every run's 555307D5.xsh and
555307D5.<kind>.vk.xpso under <cache folder>/shaders/shareable are merged.
"""
import glob
import os
import struct
import sys

import xxhash

sys.path.insert(0, os.path.dirname(__file__))
from shader_scan import containers  # noqa: E402

TITLE = '555307D5'
SDF = 'NewYetiShadersX360.sdf'
PIPELINE_RECORD = 68  # PipelineStoredDescription: description hash (8) + PipelineDescription (60)
MAX_PATCHED_FRACTION = 0.4  # more rewritten words than this: not the same shader
NO_FILE = 0xFFFFFFFF


def h64(b):
    return xxhash.xxh3_64_intdigest(b)


def read_xsh(path):
    d = open(path, 'rb').read()
    q = 8
    while q + 12 <= len(d):
        h, w = struct.unpack('<QI', d[q:q + 12])
        n = w & 0x7FFFFFFF
        if q + 12 + n * 4 > len(d):
            break
        yield h, w >> 31, d[q + 12:q + 12 + n * 4]
        q += 12 + n * 4


def read_dump(path):
    d = open(path, 'rb').read()
    q = 0
    while q + 8 <= len(d):
        t, n = struct.unpack('<2I', d[q:q + 8])
        if q + 8 + n > len(d):
            break
        yield t, d[q + 8:q + 8 + n]
        q += 8 + n


def main():
    game = sys.argv[1]
    shaders = {}  # final hash -> (type, microcode)
    sources = {}  # source microcode -> (type, sdf offset or NO_FILE)
    pipelines = {}  # description hash -> record (first-seen order)
    xsh_header = xpso_header = kind = None
    sdf = open(os.path.join(game, SDF), 'rb').read()
    for off, t, u in containers(sdf):
        sources.setdefault(u, (t, off))
    sdf_count = len(sources)
    for run in sys.argv[2:]:
        cache, _, dump = run.partition('=')
        d = os.path.join(cache, 'shaders', 'shareable')
        xsh = os.path.join(d, TITLE + '.xsh')
        header = open(xsh, 'rb').read(8)
        if xsh_header and header != xsh_header:
            sys.exit(f'{cache}: another shader storage version')
        xsh_header = header
        for h, t, u in read_xsh(xsh):
            shaders[h] = (t, u)
        for x_path in glob.glob(os.path.join(d, TITLE + '.*.vk.xpso')):
            k = os.path.basename(x_path).split('.')[1]
            if kind and k != kind:
                sys.exit(f'{x_path}: render target path {k}, other runs {kind}')
            kind = k
            x = open(x_path, 'rb').read()
            if xpso_header and x[:12] != xpso_header:
                sys.exit(f'{cache}: another pipeline storage version')
            xpso_header = x[:12]
            for p in range(12, len(x) - PIPELINE_RECORD + 1, PIPELINE_RECORD):
                r = x[p:p + PIPELINE_RECORD]
                if h64(r[8:]) == struct.unpack_from('<Q', r)[0]:
                    pipelines.setdefault(struct.unpack_from('<Q', r)[0], r)
        if dump:
            for t, u in read_dump(dump):
                sources.setdefault(u, (t, NO_FILE))

    by_len = {}
    for u, (t, off) in sources.items():
        by_len.setdefault((t, len(u)), []).append(u)
    variants = []  # (source hash, final hash, dwords, type, sdf offset, patches)
    missing = []
    for fh, (t, u) in sorted(shaders.items()):
        n = len(u) // 4
        if u in sources:
            variants.append((h64(u), fh, n, t, sources[u][1], []))
            continue
        best = None
        U = struct.unpack('>%dI' % n, u)
        for c in by_len.get((t, len(u)), []):
            C = struct.unpack('>%dI' % n, c)
            diff = [(k, U[k]) for k in range(n) if U[k] != C[k]]
            if best is None or len(diff) < len(best[1]):
                best = (c, diff)
        if best and len(best[1]) <= n * MAX_PATCHED_FRACTION:
            variants.append((h64(best[0]), fh, n, t, sources[best[0]][1], best[1]))
            continue
        missing.append((fh, t, n))
    have = {v[1] for v in variants}
    kept = []
    dropped = 0
    for dh, r in pipelines.items():  # first-seen order: the GPU code builds them in this order
        vs, ps = struct.unpack_from('<Q', r, 8)[0], struct.unpack_from('<Q', r, 24)[0]
        if vs in have and (not ps or ps in have):
            kept.append(r)
        else:
            dropped += 1

    variants.sort()
    in_sdf = sum(1 for v in variants if v[4] != NO_FILE)
    patches = []
    out = ['// Generated by tools/make_shader_prep.py from test runs. Hashes, offsets in the player\'s .sdf,',
           '// rewritten vertex fetch words and render states only; no microcode.',
           f'// {len(variants)} shaders ({in_sdf} from the .sdf, {len(variants) - in_sdf} compiled by the game '
           f'while it runs, {sum(1 for v in variants if v[5])} with rewritten words), {len(kept)} pipelines.',
           '', 'constexpr PrepShader kPrepShaders[] = {']
    for src, fh, n, t, off, diff in variants:
        out.append(f'    {{0x{src:016X}ull, 0x{fh:016X}ull, {n}, {t}, 0x{off:08X}u, {len(patches)}, {len(diff)}}},')
        patches += diff
    out.append('};')
    out.append('constexpr PrepPatch kPrepPatches[] = {')
    for k, val in patches or [(0, 0)]:
        out.append(f'    {{{k}, 0x{val:08X}u}},')
    out.append('};')
    out.append('constexpr uint8_t kPrepXshHeader[] = {' + ', '.join(str(b) for b in xsh_header) + '};')
    out.append('constexpr uint8_t kPrepXpsoHeader[] = {' + ', '.join(str(b) for b in xpso_header) + '};')
    out.append(f'constexpr const char* kPrepPipelineFileKind = "{kind}";')
    out.append(f'constexpr size_t kPrepPipelineCount = {len(kept)};')
    out.append('alignas(8) constexpr uint8_t kPrepPipelines[] = {')
    blob = b''.join(kept) or bytes(PIPELINE_RECORD)
    for p in range(0, len(blob), 34):
        out.append('    ' + ', '.join(str(b) for b in blob[p:p + 34]) + ',')
    out.append('};')
    path = os.path.join(os.path.dirname(__file__), '..', 'src', 'graw_shader_prep.inc')
    open(path, 'w', newline='\n').write('\n'.join(out) + '\n')
    print(f'.sdf: {sdf_count} distinct shaders. Recipe: {len(variants)} shaders ({in_sdf} from the .sdf, '
          f'{len(variants) - in_sdf} only from the compile hooks), {len(patches)} rewritten words, '
          f'{len(kept)} pipelines ({dropped} left out: a shader with no source); {len(missing)} cached '
          f'shaders with no source:', ' '.join(f'{h:016X}/{"vp"[t]}{n}' for h, t, n in missing[:12]))


if __name__ == '__main__':
    main()
