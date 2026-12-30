# Writes mb_kernels.h: the transforms of one or two blocks, scheduled and with registers assigned here instead of by cl (cl copies a register for every second multiply-add).
# Usage: py -3 gen.py; the file appears in the current folder and belongs into xenon/m2
# From one schedule come the instruction words for the console and the same steps in C for the PC check.
import sys
from enc import enc
class Op:
    def __init__(s,op,dst,src,unit,lat,imm=(),tied=None,low=(),mem=None): s.op=op;s.dst=dst;s.src=src;s.unit=unit;s.lat=lat;s.imm=imm;s.tied=tied;s.low=low;s.mem=mem;s.after=[]
class G:
    def __init__(g): g.ops=[];g.n=0;g.low=set();g.vc=set();g.consts={};g.keep=set();g.lastmem={}
    def new(g): g.n+=1; return g.n
    def e(g,op,src,unit,lat,imm=(),tied=None): d=g.new(); o=Op(op,d,list(src),unit,lat,imm,tied); g.ops.append(o); return d
    def load(g,base,i): d=g.new(); o=Op('lvx128',d,[],'U',4,mem=(base,i)); g.ops.append(o); return d
    def store(g,v,base,i): g.ops.append(Op('stvx128',None,[v],'U',1,mem=(base,i)))
    def k(g,name): # constant that stays in its register
        if name not in g.consts: g.consts[name]=g.load('K',KI[name])
        return g.consts[name]
    def fresh(g,name): return g.load('K',KI[name])                       # a copy that may be overwritten
    def add(g,a,b): return g.e('vaddfp128',(a,b),'L',12)
    def sub(g,a,b): return g.e('vsubfp128',(a,b),'L',12)
    def mul(g,a,b): return g.e('vmulfp128',(a,b),'L',12)
    def madd(g,a,b,c): return g.e('vmaddfp128',(a,b,c),'L',12,tied=2)     # a*b+c, c dies
    def nms(g,a,b,c): return g.e('vnmsubfp128',(a,b,c),'L',12,tied=2)     # c-a*b, c dies
    def copy(g,a): return g.e('vsldoi128',(a,a),'U',4,(0,))
    def u(g,op,*s): return g.e(op,s,'U',4)
    def l(g,op,*s): return g.e(op,s,'L',4)
    def cvt(g,a): return g.e('vcsxwfp128',(a,),'L',12,(0,))
    def fix(g,a): return g.e('vcfpsxws128',(a,),'L',12,(7,))
    def floor(g,a): return g.e('vrfim128',(a,),'L',12)
    def splat(g,a,i): return g.e('vspltw128',(a,),'U',4,(i,))
    def rlimi(g,t,b,m): return g.e('vrlimi128',(t,b),'L',4,(m,0),tied=0)
    def lowop(g,op,a,b): d=g.e(op,(a,b),'L',4); g.low|={d,a,b}; return d
    def hi16(g,a,b): c=g.k('hi'); g.vc.add(c); return g.e('vperm128',(a,b,c),'U',4)
NAMES='w1 w2 w3 w4 w5 w6 w7 half c2048 c64 cdc crnd limit one p7 q7 hi last'.split(); KI={n:i for i,n in enumerate(NAMES)}
class P: fl=12; u=4; ld=4; pairs=0; early=0; pad=0
def even(g,x,c,full):
    w2,w4,w6=g.k('w2'),g.k('w4'),g.k('w6'); p=g.madd(x[0],w4,c); q=g.mul(x[2],w2); r=g.mul(x[2],w6)
    if full: t=g.mul(x[4],w4); e=g.add(p,t); f=g.sub(p,t); q=g.madd(x[6],w6,q); r=g.nms(x[6],w2,r)
    else: e=f=p
    return [g.add(e,q),g.add(f,r),g.sub(f,r),g.sub(e,q)]
def odd(g,x,use):
    w={1:g.k('w1'),3:g.k('w3'),5:g.k('w5'),7:g.k('w7')}; T={0:{1:1,3:3,5:5,7:7},1:{1:3,3:-7,5:-1,7:-5},2:{1:5,3:-1,5:7,7:3},3:{1:7,3:-5,5:3,7:-1}}; r=[]
    for i in range(4):
        s=g.mul(x[1],w[T[i][1]])
        for j in use[1:]: t=T[i][j]; s=(g.madd if t>0 else g.nms)(x[j],w[abs(t)],s)
        r.append(s)
    return r
def ends(g,a,b,f): return [f(g.add(a[0],b[0])),f(g.add(a[1],b[1])),f(g.add(a[2],b[2])),f(g.add(a[3],b[3])),f(g.sub(a[3],b[3])),f(g.sub(a[2],b[2])),f(g.sub(a[1],b[1])),f(g.sub(a[0],b[0]))]
def turn(g,s): a,b,c,d=g.u('vmrghw128',s[0],s[2]),g.u('vmrglw128',s[0],s[2]),g.u('vmrghw128',s[1],s[3]),g.u('vmrglw128',s[1],s[3]); return [g.u('vmrghw128',a,c),g.u('vmrglw128',a,c),g.u('vmrghw128',b,d),g.u('vmrglw128',b,d)]
def block(g,full,B,O,flag):
    n=8 if full else 4; r=[g.load(B,i) for i in range(n)]
    i0=g.cvt(g.u('vupkhsh128',r[0])); x=[None]+[g.cvt(g.u('vupkhsh128',r[i])) for i in range(1,n)]
    v=[g.cvt(g.u('vupklsh128',r[i])) for i in range(n)] if full else None
    if not full: s63=g.splat(g.cvt(g.u('vupklsh128',g.load(B,7))),3)
    zero=g.k('zero'); dc=g.rlimi(g.copy(zero),i0,8); x[0]=g.rlimi(g.copy(i0),zero,8)
    c=g.nms(dc,g.k('c2048'),g.fresh('half')); cc=g.madd(g.splat(i0,0),g.k('cdc'),g.fresh('crnd'))
    def sq(xs): s=g.mul(xs[0],xs[0]); [s:=g.madd(y,y,s) for y in xs[1:]]; return s
    ac=g.add(sq(x[0::2]),sq(x[1::2])) if full else sq(x); dc64=g.mul(dc,g.k('c64'))
    if full: E=g.madd(dc64,dc,g.add(ac,g.add(sq(v[0::2]),sq(v[1::2]))))
    else: E=g.add(ac,g.mul(dc64,dc))
    use=[1,3,5,7] if full else [1,3]
    m=ends(g,even(g,x,c,full),odd(g,x,use),g.floor); P=turn(g,m[:4]); Q=turn(g,m[4:])
    if full: w=ends(g,even(g,v,g.fresh('half'),full),odd(g,v,use),g.floor); P+=turn(g,w[:4]); Q+=turn(g,w[4:])
    none=g.splat(g.l('vcmpeqfp128',ac,zero),0); P[0]=g.l('vandc128',P[0],none); Q[0]=g.l('vandc128',Q[0],none)
    if not full: P+=[None]*3+[g.mul(s63,g.k('p7'))]; Q+=[None]*3+[g.mul(s63,g.k('q7'))]; use=[1,3,7]
    a=ends(g,even(g,P,g.copy(cc),full),odd(g,P,use),g.fix); b=ends(g,even(g,Q,g.copy(cc),full),odd(g,Q,use),g.fix); lo=[g.u('vpkuwum128',a[i],b[i]) for i in range(8)]
    for i in range(8): g.store(g.hi16(a[i],b[i]),O,i)
    while len(lo)>1: lo=[g.lowop('vmaxuh',lo[i],lo[i+1]) for i in range(0,len(lo),2)]
    close=g.lowop('vcmpgtuh',lo[0],g.k('last')); big=g.l('vcmpgtfp128',g.e('vdot4fp',(E,g.k('one')),'L',14),g.k('limit')); g.store(g.l('vor128',close,big),'S',flag)
# r3 constants, r4 r5 blocks, r6 r7 results, r8 flags and saved registers; r9 r10 r11 = 16 32 48
BASE={'K':3,'A':4,'B':5,'X':6,'Y':7,'S':8}
def schedule(g,maxlive,offs):
    ops=g.ops
    for o in ops:
        if o.op=='lvx128': o.lat=P.ld
        elif o.unit=='U' and o.lat>=4: o.lat=P.u
        elif o.unit=='L' and o.lat>=12: o.lat=P.fl+(2 if o.op=='vdot4fp' else 0)
    # memory: four places from one position of a pointer, then the pointer moves
    prod={o.dst:o for o in ops if o.dst}; users={}
    for o in ops:
        for s in o.src: users.setdefault(s,[]).append(o)
    for o in ops:
        if o.tied is not None: assert len(users[o.src[o.tied]])==1 and o.src[o.tied] not in g.consts.values(),(o.op,)
    bumps=[]
    for base in BASE:
        m=[o for o in ops if o.mem and o.mem[0]==base]
        if not m or base=='S': continue
        top=max(o.mem[1] for o in m)//4; prev=None
        for q in range(top+1):
            here=[o for o in m if o.mem[1]//4==q]
            if prev: [o.after.append((prev,2)) for o in here]
            if q<top: b=Op('addi',None,[],'I',2,mem=(base,None)); b.after=[(o,0) for o in here]+([(prev,2)] if prev else []); bumps.append(b); prev=b
    allops=ops+bumps; succ={id(o):[] for o in allops}
    for o in allops:
        for s in o.src: succ[id(prod[s])].append((o,prod[s].lat))
        for p,l in o.after: succ[id(p)].append((o,l))
    h={}
    def height(o):
        st=[(o,0)]
        while st:
            a,f=st.pop()
            if id(a) in h: continue
            if f: h[id(a)]=max([l+h[id(b)] for b,l in succ[id(a)]] or [a.lat])
            else: st.append((a,1)); st+=[(b,0) for b,_ in succ[id(a)] if id(b) not in h]
        return h[id(o)]
    for o in allops: height(o)
    need={id(o):len(o.src)+len(o.after) for o in allops}; ready={id(o):0 for o in allops}; left={s:len(u) for s,u in users.items()}; avail=[o for o in allops if not need[id(o)]]; live=0; peak=0; seq=[]; cyc=0; done=0
    def delta(o):
        d=1 if o.dst else 0
        for s in set(o.src):
            if left[s]==o.src.count(s): d-=1
        return d
    half=0; prevu=None
    def pick(cyc,no):
        c=[o for o in avail if ready[id(o)]<=cyc and o.unit not in no and not(live+delta(o)>maxlive and delta(o)>0)]
        return max(c,key=lambda o:(h[id(o)]-(offs*delta(o) if live>maxlive*0.75 else 0)+(P.early if o.op=='lvx128' else 0),o.unit=='L')) if c else None
    def put(o,cyc):
        nonlocal live,peak,done
        avail.remove(o); seq.append((cyc,o)); live+=delta(o); peak=max(peak,live); done+=1
        for s in o.src: left[s]-=1
        for b,l in succ[id(o)]:
            ready[id(b)]=max(ready[id(b)],cyc+l); need[id(b)]-=1
            if not need[id(b)]: avail.append(b)
    while done<len(allops):
        o=pick(cyc,())
        if not o:
            cyc+=1
            if cyc>5000: return None
            continue
        put(o,cyc)
        if P.pairs and half==1: half=0; cyc+=1; continue               # second place of a pair that did not match: alone
        q=pick(cyc,(o.unit,))
        if q: put(q,cyc); cyc+=1; half=0
        else: cyc+=1; half=1 if P.pairs else 0
    return seq,cyc,peak
def allocate(g,seq):
    last={}; 
    for t,(c,o) in enumerate(seq):
        for s in o.src: last[s]=t
    free=list(range(8,14))+list(range(0,8))+list(range(32,64))+list(range(64,128)); reg={}; used=set()
    tied={}  # low registers must also reach through tied chains (none here)
    for t,(c,o) in enumerate(seq):
        for s in set(o.src):
            if last[s]==t and not(o.tied is not None and o.src[o.tied]==s): free.append(reg[s])
        if o.dst:
            if o.tied is not None: r=reg[o.src[o.tied]]
            else:
                ok=(lambda r:r<8) if o.dst in g.vc else (lambda r:r<14) if o.dst in g.low else (lambda r:True); c2=[r for r in free if ok(r)]
                if not c2: return None
                other=[r for r in c2 if r>=32 and r in used] or [r for r in c2 if 32<=r<64] or [r for r in c2 if r>=64 and r in used] or [r for r in c2 if r>=64]
                r=(min(c2) if o.dst in g.vc else max(c2)) if ok(20)==False else (min(other) if other else max(c2))
                free.remove(r)
            reg[o.dst]=r; used.add(r)
            if o.dst not in last: free.append(r)
    return reg,sorted(used)
def words(g,seq,reg,used,save):
    W=[];C=[]; ptr=dict(BASE); at={b:0 for b in BASE}; off=[0,9,10,11]; sv=[r for r in used if r>=64]
    def mem(op,r,base,i):
        rb=BASE[base]; k=i-at[base]; assert 0<=k<4,(base,i,at[base]); W.append(enc(op,r,off[k],rb) if k else enc(op,r,0,rb))
    li=lambda r,v:W.append(0x38000000|r<<21|v&65535); addi=lambda r,v:W.append(0x38000000|r<<21|r<<16|v&65535)
    li(9,16);li(10,32);li(11,48)
    for j,r in enumerate(sv):
        if j%4==0: addi(8,32 if j==0 else 64)
        W.append(enc('stvx128',r,off[j%4],8))
    if sv: W.append(0x7D0C4378); addi(8,-(32+64*((len(sv)-1)//4)))         # mr r12,r8: where the last registers lie
    if P.pad and len(W)&1: W.append(0x60000000)                         # the pairs of the schedule must begin on 8 bytes
    F={'vaddfp128':'__vaddfp','vsubfp128':'__vsubfp','vmulfp128':'__vmulfp','vmrghw128':'__vmrghw','vmrglw128':'__vmrglw','vpkuwum128':'__vpkuwum','vmaxuh':'__vmaxuh','vcmpgtuh':'__vcmpgtuh','vcmpgtfp128':'__vcmpgtfp','vcmpeqfp128':'__vcmpeqfp','vandc128':'__vandc','vor128':'__vor','vdot4fp':'__vmsum4fp','vrfim128':'__vrfim','vupkhsh128':'__vupkhsh','vupklsh128':'__vupklsh'}
    for c,o in seq:
        s=[reg[x] for x in o.src]; d=reg.get(o.dst)
        if o.op=='addi': addi(BASE[o.mem[0]],64); at[o.mem[0]]+=4; continue
        if o.op=='lvx128': mem('lvx128',d,*o.mem); C.append('R(%d) = K_LOAD(%s, %d);'%(d,o.mem[0],o.mem[1])); continue
        if o.op=='stvx128': mem('stvx128',s[0],*o.mem); C.append('K_STORE(%s, %d, R(%d));'%(o.mem[0],o.mem[1],s[0])); continue
        if o.op in('vmaddfp128','vnmsubfp128'): assert d==s[2]; W.append(enc(o.op,d,s[0],s[1])); C.append('R(%d) = %s(R(%d), R(%d), R(%d));'%(d,'__vmaddfp' if o.op=='vmaddfp128' else '__vnmsubfp',s[0],s[1],s[2])); continue
        if o.op=='vrlimi128': assert d==s[0]; W.append(enc(o.op,d,s[1],*o.imm)); C.append('R(%d) = __vrlimi(R(%d), R(%d), %d, %d);'%(d,d,s[1],*o.imm)); continue
        if o.op=='vsldoi128': W.append(enc(o.op,d,s[0],s[0],0)); C.append('R(%d) = R(%d);'%(d,s[0])); continue
        if o.op=='vperm128': W.append(enc(o.op,d,*s)); C.append('R(%d) = __vperm(R(%d), R(%d), R(%d));'%(d,*s)); continue
        f={'vcsxwfp128':'__vcfsx','vcfpsxws128':'__vctsxs','vspltw128':'__vspltw'}.get(o.op)
        if f: W.append(enc(o.op,d,s[0],o.imm[0])); C.append('R(%d) = %s(R(%d), %d);'%(d,f,s[0],o.imm[0])); continue
        W.append(enc(o.op,d,*s)); C.append('R(%d) = %s(%s);'%(d,F[o.op],', '.join('R(%d)'%x for x in s)))
    if sv:
        for j in reversed(range(len(sv))):
            W.append(enc('lvx128',sv[j],off[j%4],12))
            if j%4==0 and j: addi(12,-64)
    return W,C,len(sv)
KI['zero']=18
def one(parts,ml,offs):
    g=G()
    for i,full in enumerate(parts): block(g,full,'AB'[i],'XY'[i],i)
    r=schedule(g,ml,offs)
    if not r: return None
    a=allocate(g,r[0])
    if not a: return None
    W,C,sv=words(g,r[0],a[0],a[1],None); return max(r[1],len(W)/2)+sv,r[1],r[2],sv,W,C,sum(o.unit=='L' for o in g.ops),len(g.ops)
PARTS={'mbk_full1':[1],'mbk_full2':[1,1],'mbk_small1':[0],'mbk_small2':[0,0]}
# chosen by measurement on the console: float latency, permute latency, load latency, pairs, loads early, register limit, weight, padding
CHOICE={'mbk_full1':(12,4,4,0,0,50,8,1),'mbk_full2':(13,4,8,1,0,62,30,0),'mbk_small1':(12,4,4,0,0,44,0,0),'mbk_small2':(13,4,8,0,0,50,30,0)}
def setp(c): P.fl,P.u,P.ld,P.pairs,P.early=c[:5]; P.pad=c[7] if len(c)>7 else 0
def kernel(name,parts):
    best=None
    if name in CHOICE: cand=[CHOICE[name]]
    else: cand=[(12,4,4,0,0,ml,offs) for ml in (44,50,56,62,70,80,100) for offs in (0,4,12,30)]
    for c in cand:
        setp(c); r=one(parts,c[5],c[6])
        if r and(best is None or r[0]<best[0][0]): best=(r,c)
    r,c=best; print('%s: %d cycles planned, %d arithmetic of %d operations, %d words, %d registers at most, %d saved, choice %s'%(name,r[1],r[6],r[7],len(r[4]),r[2],r[3],c)); return r[4],r[5]
if __name__!='__main__': sys.argv=['']
def write():
    out=['// Written by gen.py, do not edit. Transforms of one or two blocks: coefficients (transposed) in, 16 bit residual out, flags[i] not zero = not certain, do the block again','#ifdef _XBOX','#include <ppcintrinsics.h>','#define K_ __emit']
    pc=['#else','#define R(i) v[i]','#define K_LOAD(b, i) k_load_##b(b, i)','#define K_STORE(b, i, x) k_store_##b(b, i, x)']
    for name,parts in PARTS.items():
        W,C=kernel(name,parts); sig='void %s(const void* K, const s16* A, const s16* B, s16* X, s16* Y, void* S)'%name
        out.append('extern "C" __declspec(noinline) '+sig+' {'); out+=[' '.join('K_(0x%08X);'%w for w in W[i:i+10]) for i in range(0,len(W),10)]; out.append('}')
        pc.append('static '+sig+' { V v[128];'); pc+=[' '.join(C[i:i+5]) for i in range(0,len(C),5)]; pc.append('}')
    open('mb_kernels.h','w',newline='\n').write('\n'.join(out+pc+['#undef R','#endif'])+'\n')
if __name__=='__main__': write()
