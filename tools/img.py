"""Section layout of a dumped XEX image (the .bin from rexglue dump-xex), read from its PE header.
Shared by the disassembly and scanner tools so they work on any of the game's executables."""
import struct

BASE = 0x82000000

def sections(data):
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    n = struct.unpack_from('<H', data, pe + 6)[0]; opt = struct.unpack_from('<H', data, pe + 20)[0]
    out = []
    for i in range(n):
        o = pe + 24 + opt + 40 * i
        name = data[o:o + 8].rstrip(b'\0').decode(); vsz, va = struct.unpack_from('<II', data, o + 8)
        flags = struct.unpack_from('<I', data, o + 36)[0]
        out.append((name, BASE + va, BASE + va + vsz, flags))
    return out

def pdata(data):
    """(address, count) of the .pdata table."""
    for name, lo, hi, _ in sections(data):
        if name == '.pdata':
            return lo, (hi - lo) // 8
    raise ValueError('no .pdata')

def code_ranges(data):
    """Executable sections (.text and, in GRAW, BINK)."""
    return [(lo, hi) for name, lo, hi, fl in sections(data) if fl & 0x20000000]

def pdata_starts(data):
    lo, n = pdata(data)
    starts = {}
    for i in range(n):
        b, info = struct.unpack_from('>II', data, lo - BASE + i * 8)
        if b:
            starts[b] = ((info >> 8) & 0x3FFFFF) * 4
    return starts
