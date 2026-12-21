# Decompiles every script module into work/yeti/mods/<KEY>.txt, functions named as calls print them. NOTES 58.
# modules: mod.py KEY|index -> decompiled module file; 'all' writes work/yeti/mods/KEY.txt
import sys,os,re; sys.path.insert(0,'tools/yeti')
from big import *
import dec
K={}
for i,e in enumerate(E): K.setdefault(e[1],i)
MODS={}
for i,e in enumerate(E):
    if e[2]!=0x3485: continue
    s,x,o=raw(e); w=struct.unpack_from('<%dI'%(s//4),M,o)
    ty=[E[K[v]][2] if v in K else 0 for v in w[:x]]
    st=[v for v,t in zip(w,ty) if t==0x905]; fn=[v for v,t in zip(w,ty) if t==0x1865]
    MODS[e[1]]=dict(i=i,st=st,fn=fn,var=w[1],other=[(v,t) for v,t in zip(w,ty) if t not in(0x905,0x1865)],tail=w[x:])
OWN={}
for m,v in MODS.items():
    for k,f in enumerate(v['fn']): OWN[f]=(m,'fn%02X'%k)
    for k,f in enumerate(v['st']): OWN[f]=(m,'st%02X'%k)
if __name__=='__main__':
    os.makedirs('work/yeti/mods',exist_ok=True)
    for m,v in MODS.items():
        with open('work/yeti/mods/%08X.txt'%m,'w',encoding='utf-8') as h:
            h.write('MODULE %08X idx %d vars %08X tail %s\nothers %s\n'%(m,v['i'],v['var'],' '.join('%X'%t for t in v['tail']),' '.join('%08X:%X'%z for z in v['other'])))
            for tag,l in(('st',v['st']),('fn',v['fn'])):
                for k,f in enumerate(l):
                    F=dec.F(K[f]); h.write('\n==== %s%02X  key %08X size %d\n'%(tag,k,f,F.n))
                    for p,t in F.lines(): h.write('%03X  %s\n'%(p,t))
    print(len(MODS))
