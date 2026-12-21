# Reads the script natives (index -> function) out of the campaign program's registration code into work/yeti/natives.json.
import struct,re,json
d=open('work/xexdump/Yeti_Final_Xenon/Yeti_Final_Xenon_82000000_00950000.bin','rb').read();B=0x82000000
W=lambda a: struct.unpack('>I',d[a-B:a-B+4])[0]
def sx(v): return v-0x10000 if v&0x8000 else v
# function bounds
s=0x820C1BD0
while W(s)!=0x7D8802A6: s-=4
e=0x820C3060
while W(e)!=0x4E800020 and not (W(e)>>26==18 and not W(e)&1 and W(e+4)in(0,0x7D8802A6)): e+=4
r={};m={}
for pc in range(s,e,4):
    w=W(pc);op=w>>26;a=(w>>21)&31;b=(w>>16)&31;i=sx(w&0xFFFF)
    if op==15: r[a]=(((0 if b==0 else r.get(b,0))+(i<<16))&0xFFFFFFFF)
    elif op==14: r[a]=((0 if b==0 else r.get(b,0) if b!=1 else 0x70000000)+i)&0xFFFFFFFF
    elif op==24: r[b]=r.get(a,0)|(w&0xFFFF)
    elif op==31 and (w>>1)&0x3FF==444: r[b]=r.get(a,0)|r.get((w>>11)&31,0)
    elif op==36 and b==1: m[i]=r.get(a,0)
    elif op==44 and b==1: m[i]=r.get(a,0)&0xFFFF
N={}
for o,v in m.items():
    if 0x820D0000<=v<0x82300000 and o-4 in m and m[o-4]<0x2000: N[m[o-4]]=v
if __name__=='__main__':
    print(hex(s),hex(e),len(m),len(N)); print({hex(k):hex(N[k]) for k in (0x52,0x7D,0x154,0x74,0x102,0x103,0x771,0x2A8,0x6E0) if k in N})
    json.dump(N,open('work/yeti/natives.json','w'))
