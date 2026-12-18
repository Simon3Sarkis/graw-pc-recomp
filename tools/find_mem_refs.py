"""Find lis+addi / lis+load/store (D-form) pairs that reach an address: find_mem_refs.py <bin> <addr> [window]"""
import struct, sys
data = open(sys.argv[1], 'rb').read(); target = int(sys.argv[2], 16)
win = int(sys.argv[3]) if len(sys.argv) > 3 else 24
hi = (target + 0x8000) >> 16 & 0xFFFF; lo = target & 0xFFFF
OPS = {14:'addi',32:'lwz',33:'lwzu',34:'lbz',35:'lbzu',36:'stw',37:'stwu',38:'stb',39:'stbu',40:'lhz',
       42:'lha',44:'sth',48:'lfs',50:'lfd',52:'stfs',54:'stfd',58:'ld/lwa',62:'std'}
for off in range(0, len(data) - 4, 4):
    w = struct.unpack_from('>I', data, off)[0]
    if w >> 26 == 15 and (w >> 16) & 31 == 0 and w & 0xFFFF == hi:
        rd = (w >> 21) & 31
        for k in range(1, win):
            if off + 4 * k + 4 > len(data): break
            w2 = struct.unpack_from('>I', data, off + 4 * k)[0]
            op = w2 >> 26
            if op in OPS and (w2 >> 16) & 31 == rd:
                d = w2 & 0xFFFF
                if op in (58, 62): d &= 0xFFFC
                if d == lo:
                    print(f"{0x82000000 + off + 4*k:08X} {OPS[op]}")
            # stop if rd overwritten by a non-memory op writing rd
            if op in (14, 15, 24, 31) and (w2 >> 21) & 31 == rd and op != 31:
                if not (op == 14 and (w2 >> 16) & 31 == rd and (w2 & 0xFFFF) == lo): break
