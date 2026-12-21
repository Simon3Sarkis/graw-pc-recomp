# Decompiles one YETI script resource: python tools/yeti/dec.py <index or 8-digit key>. Run natives.py first. NOTES 58.
# decompile YETI script functions: dec.py index [index..]
import sys,struct,json; sys.path.insert(0,'tools/yeti')
from big import *
NAT={int(k):v for k,v in json.load(open('work/yeti/natives.json')).items()}
img=open('work/xexdump/Yeti_Final_Xenon/Yeti_Final_Xenon_82000000_00950000.bin','rb').read()
NARG=img[0x64B060:0x64B060+64]
NAME={0x52:'GetInput',0x7F:'Len',0x7E:'atan2',0x8D:'clamp',0x774:'remap',0xE8:'curveEval',0x7D:'smooth7D',0x154:'curve154',0x74:'playerconst74',0x2A8:'FrameTime',0x5A:'PadConnected',0xD:'Print'}
AS={1:'=',2:'+=',3:'-=',4:'*=',5:'/=',6:'&=',7:'|=',8:'^=',9:'<<=',10:'>>=',11:'&&=',12:'||='}
BI={1:'+',2:'-',3:'*',4:'/',5:'%',6:'&',7:'|',8:'^',9:'<<',10:'>>',11:'&&',12:'||',13:'**',14:'==',15:'<',16:'>',17:'<=',18:'>=',19:'!='}
T={0:'v0',1:'b',2:'s8',3:'u8',4:'s16',5:'u16',6:'i',7:'u',8:'f',9:'vec',10:'mat',11:'str',12:'obj'}
class F:
    def __init__(s,i):
        s.e=E[i]; sz,x,o=raw(s.e); s.d=M[o:o+sz]; s.n=sz; s.refs=[]; s.x0=x; s.R=list(struct.unpack_from('<%dI'%x,s.d,0)); s.ri=0
    def u(s,p): return struct.unpack_from('<I',s.d,p)[0]
    def r(s,p):
        v=s.u(p)
        if v==0 and s.ri<len(s.R): v=s.R[s.ri]; s.ri+=1
        return v
    def f(s,p): return struct.unpack_from('<f',s.d,p)[0]
    def x(s,p):
        w=s.u(p); a=w>>16; op=(w>>8)&0x3F; fl=w&255; q=p+4; sa=a-65536 if a&0x8000 else a
        hi,lo=a>>8,a&255
        if op==0: return 'FRAME %d'%a,q
        if op in(5,6,0x13): return 'nop',q
        if op==1:
            if fl in(1,): return ('true' if a else 'false'),q
            if fl in(2,4): return str(sa),q
            if fl in(3,5,0x20): return hex(a) if a>9 else str(a),q
            if fl in(6,7): return hex(s.u(q)),q+4
            if fl==8: return ('0.0' if a==0xFFFF else '%g'%s.f(q)),(q if a==0xFFFF else q+4)
            if fl==9: return ('vec0' if a==0xFFFF else 'vec(%g,%g,%g)'%struct.unpack_from('<3f',s.d,q)),(q if a==0xFFFF else q+12)
            if fl==11:
                t=s.d[q:q+4*(a&0x7FFF)].split(b'\0')[0].decode('latin1'); return repr(t),q+4*(a&0x7FFF)
            if a==0xFFFF: return '0:t%X'%fl,q
            v=s.r(q); return '#%08X:t%X'%(v,fl),q+4
        if op in(2,3,4,7,8,9):
            if fl!=0x23 and (sa if op in(2,7) else a)==0x7FFF: a=sa=s.u(q); q+=4
            nm={2:'L',3:'m',4:'G'}[op if op<5 else op-5]
            r='%s%s:%s'%(nm,('%d'%sa if nm=='L' else '%X'%a),T.get(fl&0x7F,'t%X'%fl)) 
            return ('&' if op>=7 else '')+r,q
        if op==0xA: return 'self',q
        if op==0xB: return 'mainobj',q
        if op==0xC:
            l,q=s.x(q); r,q=s.x(q); return '%s %s %s'%(l.lstrip('&'),AS.get(fl,'?%d='%fl),r),q
        if op==0xD:
            v,q=s.x(q)
            if fl==5: return '%s.%s'%(v,'xyz'[a] if a<3 else a),q
            if fl in(6,7,8,9): return {6:'%s++',7:'%s--',8:'++%s',9:'--%s'}[fl]%v.lstrip('&'),q
            return {1:'~',2:'!',3:'-',4:'sq'}.get(fl,'un%d '%fl)+'('+v+')',q
        if op==0xE:
            l,q=s.x(q); r,q=s.x(q); return '(%s %s %s)'%(l,BI.get(fl,'op%d'%fl),r),q
        if op==0xF:
            sig=((a>>13)<<4)|(fl&15); n=NARG[sig>>1]; L=[]
            for _ in range(n): v,q=s.x(q); L.append(v)
            i=a&0x1FFF; return '%s(%s)'%(NAME.get(i,'n%X_%X'%(i,NAT.get(i,0))),', '.join(L)),q
        if op==0x10:
            pre=''
            if fl&0x40: pre='<%08X>'%s.u(q); q+=4
            obj=''
            if fl&8: obj,q=s.x(q); k=s.r(q); q+=4; obj+='.%08X'%k; s.refs.append(k)
            if fl&0x10: k=s.r(q); q+=4; obj+='::%08X'%k; s.refs.append(k)
            L=[]
            if fl&0x40:
                for _ in range(hi): v,q=s.x(q); L.append('out '+v)
            for _ in range(fl&7): v,q=s.x(q); L.append(v)
            return '%s%sfn%02X%s(%s)'%(obj,'.' if obj else '',lo,pre,', '.join(L)),q
        if op==0x11:
            if a&0x200:
                v,q=s.x(q); return 'STATE(%s)'%v,q
            return 'STATE %02X fl%X'%(lo,hi),q
        if op==0x12:
            v,q=s.x(q)
            if hi==8 and lo==6: return 'float(%s)'%v,q
            return '(%s)%s'%(T.get(hi,hex(hi)),v),q
        if op==0x14:
            L=[]
            for _ in range(fl&7): v,q=s.x(q); L.append(v)
            return 'WAIT%d(%s)'%(a,', '.join(L)),q
        if op==0x15:
            i,q=s.x(q); b,q=s.x(q); return '%s[%s]'%(b,i),q
        if op==0x1E:
            i,q=s.x(q); j,q=s.x(q); b,q=s.x(q); return '%s[%s*%d][%s]'%(b,i,a,j),q
        if op==0x16:
            pre=''
            if a&1: k=s.r(q); q+=4
            if a&2: o,q=s.x(q); pre=o
            if a&1: pre+='::%08X'%k; s.refs.append(k)
            v,q=s.x(q); amp='&' if v.startswith('&') else ''
            return amp+pre+'.'+v.lstrip('&'),q
        if op==0x17:
            v,q=s.x(q); return 'IFNOT %s GOTO %03X'%(v,p+4*sa),q
        if op==0x18: return 'GOTO %03X'%(p+4*sa),q
        if op==0x19:
            L=[]
            for _ in range(hi): v,q=s.x(q); L.append(v)
            return 'RETURN(%s) pop %d'%(', '.join(L),lo),q
        if op==0x1A:
            a1,q=s.x(q);b1,q=s.x(q);c1,q=s.x(q); return 'TRI(%s; %s; %s)'%(a1,b1,c1),q
        if op==0x1B:
            if fl&0x7F&0x40: return 'EVERY(%d) else %03X'%(fl&0x3F,p+4*sa),q
            if fl&0x80: return 'EVERYMASK(%d) else %03X'%(fl&0x3F,p+4*sa),q
            v,q=s.x(q); return 'EVERY(%s) else %03X'%(v,p+4*sa),q
        if op==0x1C: v,q=s.x(q); return 'SWITCH %s'%v,q
        if op==0x1D: return 'CASE %d fl%d -> %08X'%(a,fl,s.u(q)),q+4 if fl!=3 else q+4
        return '?op%02X a%04X fl%02X'%(op,a,fl),q
    def lines(s):
        p=4*s.x0; out=[]; s.ri=0
        while p<s.n:
            if s.u(p)==0xFFFFFFFF or s.u(p)==0xFFFF0000: break
            try: t,q=s.x(p)
            except Exception as ex: out.append((p,'!! %s %08X'%(ex,s.u(p) if p+4<=s.n else 0))); break
            out.append((p,t)); p=q
        s.end=p; return out
if __name__=='__main__':
    for a in sys.argv[1:]:
        i=int(a) if len(a)<7 else [k for k,e in enumerate(E) if e[1]==int(a,16)][0]; f=F(i); print('==== %d key %08X type %X size %d'%(i,f.e[1],f.e[2],f.n))
        for p,t in f.lines(): print('%03X  %s'%(p,t))
