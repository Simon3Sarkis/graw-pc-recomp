"""Print an Xbox 360 XEX2 header: IDs, version, entry, import libraries, and (with the dumped image)
the PE sections. xexinfo.py <file.xex> [<dumped image .bin>]"""
import struct, sys

def u32(d, o): return struct.unpack_from('>I', d, o)[0]
def u16(d, o): return struct.unpack_from('>H', d, o)[0]

def ver(v):
    return f"{v >> 28}.{(v >> 24) & 0xF}.{(v >> 8) & 0xFFFF}.{v & 0xFF}"

d = open(sys.argv[1], 'rb').read()
assert d[:4] == b'XEX2', 'not XEX2'
mod_flags, pe_off, _, sec_off, nopt = u32(d, 4), u32(d, 8), u32(d, 12), u32(d, 16), u32(d, 20)
print(f"module flags {mod_flags:08X}, pe at {pe_off:X}, security info at {sec_off:X}, {nopt} optional headers")
for i in range(nopt):
    key, val = u32(d, 24 + 8 * i), u32(d, 28 + 8 * i)
    if key == 0x00040006:
        media, v, bv, tid = u32(d, val), u32(d, val + 4), u32(d, val + 8), u32(d, val + 12)
        plat, etype, disc, ndisc = d[val + 16], d[val + 17], d[val + 18], d[val + 19]
        save = u32(d, val + 20)
        print(f"execution: title {tid:08X} media {media:08X} version {ver(v)} base {ver(bv)} "
              f"disc {disc}/{ndisc} platform {plat} type {etype} savegame {save:08X}")
    elif key == 0x00010100: print(f"entry point {val:08X}")
    elif key == 0x00010201: print(f"image base {val:08X}")
    elif key == 0x00020200: print(f"default stack {val:X}")
    elif key == 0x00020301: print(f"default fs cache {val:X}")
    elif key == 0x00020401: print(f"default heap {val:X}")
    elif key == 0x00030000: print(f"system flags {val:08X}")
    elif key == 0x000183FF:
        size = u32(d, val); s = d[val + 4:val + size].split(b'\0')[0].decode('latin1')
        print(f"original PE name {s}")
    elif key == 0x000080FF:
        size = u32(d, val); print(f"bounding path {d[val + 4:val + size].split(b'\0')[0].decode('latin1')}")
    elif key == 0x000200FF:
        print(f"TLS: {u32(d, val)} slots, raw {u32(d, val + 4):08X} data {u32(d, val + 8)} raw size {u32(d, val + 12)}")
    elif key == 0x000002FF:
        size = u32(d, val)
        for o in range(val + 4, val + size, 16):
            name = d[o:o + 8].split(b'\0')[0].decode('latin1')
            print(f"resource {name} at {u32(d, o + 8):08X} size {u32(d, o + 12):X}")
    elif key == 0x000003FF:
        print(f"file format: encryption {u16(d, val + 4)} compression {u16(d, val + 6)}")
    elif key == 0x000103FF:
        size, strsz, nlib = u32(d, val), u32(d, val + 4), u32(d, val + 8)
        names = [s.decode() for s in d[val + 12:val + 12 + strsz].split(b'\0') if s]
        o = val + 12 + strsz
        for _ in range(nlib):
            lsz = u32(d, o); lver, lmin = u32(d, o + 0x24 - 8 + 4), u32(d, o + 0x24 - 4 + 4)
            nameidx, cnt = u16(d, o + 0x24), u16(d, o + 0x26)
            print(f"import {names[nameidx & 0xFF]}: version {ver(u32(d, o + 0x1C))} (min {ver(u32(d, o + 0x20))}), {cnt} records")
            o += lsz
    elif key == 0x00040310: pass
    elif key == 0x00040404: pass
    elif key == 0x000405FF: pass
    else:
        print(f"header {key:08X} = {val:08X}")

if len(sys.argv) > 2:
    b = open(sys.argv[2], 'rb').read()
    pe = struct.unpack_from('<I', b, 0x3C)[0]
    n = struct.unpack_from('<H', b, pe + 6)[0]; opt = struct.unpack_from('<H', b, pe + 20)[0]
    base = 0x82000000
    for i in range(n):
        o = pe + 24 + opt + 40 * i
        name = b[o:o + 8].rstrip(b'\0').decode(); vsz, va = struct.unpack_from('<II', b, o + 8)
        flags = struct.unpack_from('<I', b, o + 36)[0]
        print(f"section {name:8} {base + va:08X}-{base + va + vsz:08X} flags={flags:08X}")
