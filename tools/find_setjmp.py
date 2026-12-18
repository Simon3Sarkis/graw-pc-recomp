"""Find setjmp/longjmp candidates: code saving or loading f14..f31 through r3 (jmp_buf).
find_setjmp.py <bin>"""
import struct, sys, os
sys.path.insert(0, os.path.dirname(__file__)); import img
d = open(sys.argv[1], 'rb').read(); starts = img.pdata_starts(d)
for lo, hi in img.code_ranges(d):
    for a in range(lo, hi, 4):
        x = struct.unpack_from('>I', d, a - img.BASE)[0]
        op, fr, ra = x >> 26, (x >> 21) & 31, (x >> 16) & 31
        if op in (54, 50) and fr == 14 and ra in (3, 4, 5, 6, 7):
            nxt = struct.unpack_from('>I', d, a + 4 - img.BASE)[0]
            if nxt >> 26 == op and (nxt >> 21) & 31 == 15:
                fn = max((s for s in starts if s <= a), default=0)
                inside = fn and a < fn + starts[fn]
                print(f"{a:08X} {'stfd' if op == 54 else 'lfd'} f14,(r{ra})  pdata fn {fn:08X} {'inside' if inside else 'NOT inside'}")
