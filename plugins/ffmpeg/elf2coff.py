# From NXEfix (codec/elf2coff.py) by GOffrier-DEV, Copyright 2026 GOffrier-DEV, GPL-2.0-or-later. Changed for Jupiter: only names beginning with jff_, jx and av_xenon_ stay visible, so that FFmpeg's C library cannot meet the SDK's, and every function gets an entry in .pdata and a handler for faults (guard.cpp).
# RXDK clang ELF64 BE PowerPC object -> XDK COFF PPCBE object. usage: elf2coff.py out_dir in.o...
import sys,struct,os
def conv(fn,out):
    d=open(fn,'rb').read(); sh,=struct.unpack_from('>Q',d,40); es,n,si=struct.unpack_from('>HHH',d,58)
    H=[list(struct.unpack_from('>IIQQQQIIQQ',d,sh+i*es)) for i in range(n)]
    cs=lambda o:d[o:d.index(b'\0',o)].decode()
    nm=[cs(H[si][4]+h[0]) for h in H]; st=next(i for i,h in enumerate(H) if h[1]==2); so=H[H[st][6]][4]
    syms=[struct.unpack_from('>IBBHQQ',d,H[st][4]+i*24) for i in range(H[st][5]//24)]
    keep=[i for i,h in enumerate(H) if h[2]&2 and h[5] and not nm[i].startswith(('.eh_frame','.pdata','.xdata'))]
    # In front of every function of its own section: the handler for faults (guard.cpp) and a word for it, as the SDK's compiler does it, 8 bytes before the function
    front={y[3]:max(16,H[y[3]][8]) for y in syms if y[3] in keep and y[4]==0 and y[1]&15==2 and y[5] and H[y[3]][2]&4 and H[y[3]][1]!=8}; sh=lambda i: front.get(i,0)
    num={s:k+1 for k,s in enumerate(keep)}; data={}; rel={s:[] for s in keep}
    tab=[]; strs=bytearray(b'\0\0\0\0')
    def name(s):
        b=s.encode()
        if len(b)<=8: return b.ljust(8,b'\0')
        o=len(strs); strs.extend(b+b'\0'); return struct.pack('<II',0,o)
    def cname(i):
        h=H[i]; f=h[2]
        if h[1]==8: return '.bss',0xC0000080
        if f&4: return '.text',0x60000020
        if f&1 and not nm[i].startswith('.data.rel.ro'): return '.data',0xC0000040
        return '.rdata',0x40000040
    out_=lambda y: 2 if y[1]>>4 and cs(so+y[0]).startswith(('jff_', 'jx_', 'jxv_', 'jxh_', 'jxr_', 'av_xenon_')) else 3
    cand={}; at={id(y):i for i,y in enumerate(syms)}
    for y in syms:
        if y[3] in num and y[0] and (y[1]&15) in(1,2) and y[4]==0: 
            if y[3] not in cand or y[1]>>4: cand[y[3]]=y
    secsym={}; idx={}
    def add(rec,aux=b''): i=sum(len(t)//18 for t in tab); tab.append(rec+aux); return i
    cnt=[0]
    # section symbols first with their COMDAT leader
    for s in keep:
        cn,fl=cname(s); secsym[s]=cnt[0]
        com=s in cand
        nr=0
        tab.append((s,cn)); cnt[0]+=2
        if com:
            y=cand[s]; idx[at[id(y)]]=cnt[0]; tab.append(('sym',cs(so+y[0]),sh(s),num[s],0x20 if fl&0x20 else 0,out_(y))); cnt[0]+=1
    for i,y in enumerate(syms):
        if i in idx or not y[0]: continue
        if y[3]==0: idx[i]=cnt[0]; tab.append(('sym',cs(so+y[0]),0,0,0,2)); cnt[0]+=1
        elif y[3] in num and (y[1]&15)!=3: idx[i]=cnt[0]; tab.append(('sym',cs(so+y[0]),y[4]+sh(y[3]),num[y[3]],0,out_(y))); cnt[0]+=1
    hand=cnt[0]; tab.append(('sym','jx_fault_handler',0,0,0x20,2)); cnt[0]+=1
    lab={}
    def target(si_,a):
        y=syms[si_]
        if a==0 and si_ in idx: return idx[si_]
        if y[3]==0: raise SystemExit('undef+addend '+cs(so+y[0]))
        k=(y[3],y[4]+a+sh(y[3]))
        if k[1]==0: return secsym[k[0]]
        if k not in lab: lab[k]=cnt[0]; tab.append(('sym','$L%d'%len(lab),k[1],num[k[0]],0,3)); cnt[0]+=1
        return lab[k]
    for s in keep:
        data[s]=bytearray(sh(s))+bytearray(d[H[s][4]:H[s][4]+H[s][5]]) if H[s][1]!=8 else None
        if sh(s): rel[s].append((sh(s)-8,hand,2))
    for h in H:
        if h[1]!=4 or h[7] not in num: continue
        s=h[7]; b=data[s]
        for k in range(h[5]//24):
            o,info,a=struct.unpack_from('>QQq',d,h[4]+k*24); t=info&0xffffffff; o+=sh(s); q=target(info>>32,a)
            if t==1: b[o:o+4]=bytes(4); rel[s].append((o,q,2))
            elif t==10: w,=struct.unpack_from('>I',b,o); struct.pack_into('>I',b,o,(w&0xFC000003)|((-o)&0x03FFFFFC)); rel[s].append((o,q,6))
            elif t in(4,6): # LO / HA; o addresses the halfword
                assert o%4==2,(o,t); b[o:o+2]=b'\0\0'; rel[s]+= [(o-2,q,0x11 if t==4 else 0x10),(o-2,0,0x12)]
            else: raise SystemExit('%s: reloc %d in %s'%(fn,t,nm[s]))
    # the table of functions, one entry and one section each, bound to the section of the function: where it begins; length, 32 bit code, and that it has a handler
    pr=[]; bare=0; had=set()
    for i,y in enumerate(syms):
        if y[3] not in num or y[1]&15!=2 or not y[5] or not H[y[3]][2]&4 or H[y[3]][1]==8 or (y[3],y[4]) in had: continue      # a function with two names has one entry
        had.add((y[3],y[4])); own=y[4]==0 and sh(y[3]); bare+=not own; pr.append((y[3],target(i,0),struct.pack('>II',0,(0xC0000000 if own else 0x40000000)|y[5]//4<<8)))      # no prolog: nobody shall walk over it
    print('%d functions with the handler for faults, %d without'%(len(pr)-bare,bare)); total=len(keep)+len(pr); assert total<32767
    if bare: raise SystemExit('%d functions are not at the start of a section and have no handler for faults: link with --unique'%bare)      # a fault below one of them can stop the console
    # layout
    off=20+40*total; hd=bytearray(); body=bytearray()
    import math
    for s in keep:
        cn,fl=cname(s); al=max(1,H[s][8]); fl|=(int(math.log2(al))+1)<<20
        if s in cand: fl|=0x1000
        p=0 if data[s] is None else off+len(body)
        if data[s] is not None: body+=bytes(data[s])+bytes(-len(data[s])%4)
        rp=off+len(body) if rel[s] else 0
        assert len(rel[s])<65535
        for r in rel[s]: body+=struct.pack('<IIH',*r)
        body+=bytes(-len(body)%4)
        hd+=cn.encode().ljust(8,b'\0')+struct.pack('<IIIIIIHHI',0,0,H[s][5]+sh(s),p,rp,0,len(rel[s]),0,fl)
    more=[]
    for k,(sec,q,e) in enumerate(pr):
        p=off+len(body); body+=e+struct.pack('<IIH',0,q,2)+b'\0\0'; hd+=b'.pdata\0\0'+struct.pack('<IIIIIIHHI',0,0,8,p,p+8,0,1,0,0x40400040|(0x1000 if sec in cand else 0))
        more.append(b'.pdata\0\0'+struct.pack('<IhHBB',0,len(keep)+k+1,0,3,1)+struct.pack('<IHHIHB3x',8,1,0,0,num[sec] if sec in cand else 0,5 if sec in cand else 0))
    T=b''
    for t in tab:
        if t[0]=='sym': T+=name(t[1])+struct.pack('<IhHBB',t[2],t[3],t[4],t[5],0)
        else:
            s=t[0]; T+=name(t[1])+struct.pack('<IhHBB',0,num[s],0,3,1)+struct.pack('<IHHIHB3x',H[s][5]+sh(s),len(rel[s]),0,0,0,1 if s in cand else 0)
    T+=b''.join(more); struct.pack_into('<I',strs,0,len(strs))
    open(out,'wb').write(struct.pack('<HHIIIHH',0x1F2,total,0,off+len(body),len(T)//18,0,0x180)+hd+body+T+strs)
os.makedirs(sys.argv[1],exist_ok=True)
for f in sys.argv[2:]: conv(f,os.path.join(sys.argv[1],os.path.basename(f)[:-2]+'.obj'))
