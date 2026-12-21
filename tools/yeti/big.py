# The YETI campaign's Yeti.big: index and raw resources (the player's own file; nothing of it is kept here).
# Yeti.big: 0x80 header (u32 magic 'R', u32 count at +4), count x {u32 pos, u32 key, u16 type}, then data at BASE + pos.
# pos 0xFEcciiii: several copies; cc >> 3 of them, places in the u32 list of resource 0 from index iiiii.
import struct,mmap
F=open('game/Yeti.big','rb'); M=mmap.mmap(F.fileno(),0,access=mmap.ACCESS_READ)
N=struct.unpack_from('<I',M,4)[0]; BASE=0x80+10*N
E=[struct.unpack_from('<IIH',M,0x80+10*i) for i in range(N)]
LISTN=struct.unpack_from('<I',M,BASE+8)[0]
def places(p):
    if p>>24!=0xFE: return [p]
    n=(p>>19)&31; i=p&0x7FFFF
    return list(struct.unpack_from('<%dI'%n,M,BASE+12+4*i))
def raw(e,k=0):
    o=BASE+places(e[0])[k]; size,x=struct.unpack_from('<II',M,o)
    return size,x,o+8
