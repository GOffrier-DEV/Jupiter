# VMX128 instruction words, for the operations gen.py uses
B3={'vaddfp128':0x14000010,'vsubfp128':0x14000050,'vmulfp128':0x14000090,'vmaddfp128':0x140000D0,'vmaddcfp128':0x14000110,'vnmsubfp128':0x14000150,'vdot4fp':0x140001D0,'vor128':0x140002D0,'vand128':0x14000210,'vandc128':0x14000250,'vpkuwum128':0x14000380,
    'vmrghw128':0x18000300,'vmrglw128':0x18000340,'vcmpeqfp128':0x18000000,'vcmpgtfp128':0x18000100,'vcmpequw128':0x18000200}
B2={'vrfim128':0x18000330,'vcsxwfp128':0x180002B0,'vcfpsxws128':0x18000230,'vspltw128':0x18000730,'vupkhsh128':0x180007A0,'vupklsh128':0x180007E0}
LO={'vmaxuh':0x10000042,'vor':0x10000484,'vcmpgtuh':0x10000246,'vadduwm':0x10000080,'vandc':0x10000444}
def D(d): return (d&31)<<21|(d>>5)<<2
def Bb(b): return (b&31)<<11|b>>5
def A(a): return (a&31)<<16|(a>>5&1)<<5|(a>>6)<<10
def enc(op,*r):
    if op in B3: d,a,b=r[:3]; return B3[op]|D(d)|A(a)|Bb(b)
    if op=='vperm128': d,a,b,c=r; return 0x14000000|D(d)|A(a)|Bb(b)|c<<6
    if op=='vrlimi128': d,b,m,z=r; return 0x18000710|D(d)|Bb(b)|m<<16|z<<6
    if op in B2: d,b=r[:2]; i=r[2] if len(r)>2 else 0; return B2[op]|D(d)|Bb(b)|i<<16
    if op in LO: d,a,b=r; assert max(r)<32,(op,r); return LO[op]|d<<21|a<<16|b<<11
    if op in('vmaddfp','vnmsubfp'): d,a,c,b=r; assert max(r)<32; return 0x10000000|d<<21|a<<16|b<<11|c<<6|(46 if op=='vmaddfp' else 47)
    if op=='vsldoi128': d,a,b,n=r; return 0x10000010|D(d)|A(a)|Bb(b)|n<<6
    if op=='lvx128': d,ra,rb=r; return 0x100000C3|D(d)|ra<<16|rb<<11
    if op=='stvx128': d,ra,rb=r; return 0x100001C3|D(d)|ra<<16|rb<<11
    raise KeyError(op)
