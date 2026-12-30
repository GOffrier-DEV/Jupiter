// One direction of params.hlsl, included once per direction with DIR defined.
#undef NEAR
#undef ROWS
#undef IDS
// neighbour's four vectors: DIR 0 its last column (n0 = rows 0, 1; n1 = rows 2, 3), DIR 1 its last row
#if DIR==0
#define NEAR(s,m,n0,n1) { float ix=(m)*2, iy=ix+1; float4 h0,h1; asm{ \
 vfetch_full h0.xy__,ix,s,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Stride=8,Offset=3,PrefetchCount=5 \
 vfetch_mini h0.__xy,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Offset=7 \
 vfetch_full h1.xy__,iy,s,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Stride=8,Offset=3,PrefetchCount=5 \
 vfetch_mini h1.__xy,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Offset=7 }; n0=h0;n1=h1; }
#else
#define NEAR(s,m,n0,n1) { float ix=m; float4 h0,h1; asm{ \
 vfetch_full h0,ix,s,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=16,Offset=12,PrefetchCount=4 \
 vfetch_mini h1,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=14 }; n0=h0;n1=h1; }
#endif
// the four rows (DIR 0: one row, edges 0..3; DIR 1: edge above the row, columns 0..3)
#if DIR==0
#define ROWS(r,p,n,q) r[0]=far4(float4(n##0.xy,p[0].xy),float4(p[0].zw,p[1].xy),q[0],q[1]); r[1]=far4(float4(n##0.zw,p[2].xy),float4(p[2].zw,p[3].xy),q[2],q[3]); \
 r[2]=far4(float4(n##1.xy,p[4].xy),float4(p[4].zw,p[5].xy),q[4],q[5]); r[3]=far4(float4(n##1.zw,p[6].xy),float4(p[6].zw,p[7].xy),q[6],q[7]);
#else
#define ROWS(r,p,n,q) r[0]=far4(n##0,n##1,q[0],q[1]); r[1]=far4(p[0],p[1],q[2],q[3]); r[2]=far4(p[2],p[3],q[4],q[5]); r[3]=far4(p[4],p[5],q[6],q[7]);
#endif
// 1 where the picture ids differ; same order of the results. o = ids of the P side's list, n = neighbour's, q = Q side's list
#if DIR==0
#define IDS(r,o,n,q) { float4 u=float4(n.y,o.xxy)!=q.xxyy, l=float4(n.w,o.zzw)!=q.zzww; r[0]=u;r[1]=u;r[2]=l;r[3]=l; }
#else
#define IDS(r,o,n,q) r[0]=n.zzww!=q.xxyy; r[1]=o.xxyy!=q.xxyy; r[2]=o.xxyy!=q.zzww; r[3]=o.zzww!=q.zzww;
#endif
void SIDE(float i,float4 r0v,float4 r1v,float4 r2v,float4 r3v,float4 r4v,float4 r5v,float4 r6v,float4 r7v,float4 v[8]
#if LISTS==2
  ,float4 z[8]
#endif
  )
{
  float4 n1v,n2v,n7v; 
#if DIR==1 && defined(MBAFF)
  float nb=max(pairOf(i).up,0);
#else
  float nb=max(i-(DIR?Size.x:1),0);
#endif
  asm{ vfetch_full n1v,nb,vfR,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=8,Offset=1,PrefetchCount=7
#if LISTS==2
    vfetch_mini n2v,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=2
#endif
    vfetch_mini n7v,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=7 };
  float4 s[4],q[4]; float4 near0,near1;
  NEAR(vfM,nb,near0,near1)
  ROWS(s,v,near,v) IDS(q,r1v,n1v,r1v) s[0]=max(s[0],q[0]); s[1]=max(s[1],q[1]); s[2]=max(s[2],q[2]); s[3]=max(s[3],q[3]);
#if LISTS==2
  float4 over0,over1,c[4]; NEAR(vfN,nb,over0,over1)
  ROWS(q,z,over,z) s[0]=max(s[0],q[0]); s[1]=max(s[1],q[1]); s[2]=max(s[2],q[2]); s[3]=max(s[3],q[3]); IDS(q,r2v,n2v,r2v) s[0]=max(s[0],q[0]); s[1]=max(s[1],q[1]); s[2]=max(s[2],q[2]); s[3]=max(s[3],q[3]);
  ROWS(c,v,near,z) IDS(q,r1v,n1v,r2v) c[0]=max(c[0],q[0]); c[1]=max(c[1],q[1]); c[2]=max(c[2],q[2]); c[3]=max(c[3],q[3]);
  ROWS(q,z,over,v) c[0]=max(c[0],q[0]); c[1]=max(c[1],q[1]); c[2]=max(c[2],q[2]); c[3]=max(c[3],q[3]); IDS(q,r2v,n2v,r1v) s[0]*=max(c[0],q[0]); s[1]*=max(c[1],q[1]); s[2]*=max(c[2],q[2]); s[3]*=max(c[3],q[3]);
#endif
  // coefficients: 2 where the block on either side has some
  float4 f[4]; float2 bits=r7v.zw;
  f[0]=frac(bits.x*BITS4)>=.5; f[1]=frac(bits.x*BITS4*.0625)>=.5; f[2]=frac(bits.y*BITS4)>=.5; f[3]=frac(bits.y*BITS4*.0625)>=.5;
#if DIR==0
  float4 nf={frac(n7v.zz*float2(.0625,.00390625)),frac(n7v.ww*float2(.0625,.00390625))}; nf=nf>=.5; // column 3 of the left MB
  s[0]=max(s[0],2*max(f[0],float4(nf.x,f[0].xyz))); s[1]=max(s[1],2*max(f[1],float4(nf.y,f[1].xyz))); s[2]=max(s[2],2*max(f[2],float4(nf.z,f[2].xyz))); s[3]=max(s[3],2*max(f[3],float4(nf.w,f[3].xyz)));
  float4 floor3={r0v.x>1?3:0,(r0v.z>1?3:0).xxx}, mask={r0v.x>0,1-r0v.w,1,1-r0v.w}; mask.yzw*=r0v.z>0;
  s[0]=max(s[0],floor3)*mask; s[1]=max(s[1],floor3)*mask; s[2]=max(s[2],floor3)*mask; s[3]=max(s[3],floor3)*mask;
  float A0=r3v.y,B0=r4v.x,A1=r4v.w,B1=r5v.z,A2=r6v.y,B2=r7v.x, strong=r0v.x>3;
#else
  float4 nf=frac(n7v.w*BITS4*.0625)>=.5;
  s[0]=max(s[0],2*max(f[0],nf)); s[1]=max(s[1],2*max(f[1],f[0])); s[2]=max(s[2],2*max(f[2],f[1])); s[3]=max(s[3],2*max(f[3],f[2]));
  
#ifdef MBAFF // 2: between a frame and a field pair: at least 1, whatever the vectors say
  float in3=r0v.z>1?3:0, on=r0v.z>0; s[0]=max(s[0],r0v.y>2?3:r0v.y>1?1:0)*(r0v.y>0);
#else
  float in3=r0v.z>1?3:0, on=r0v.z>0; s[0]=max(s[0],r0v.y>1?3:0)*(r0v.y>0);
#endif
  s[1]=max(s[1],in3)*(1-r0v.w)*on; s[2]=max(s[2],in3)*on; s[3]=max(s[3],in3)*(1-r0v.w)*on;
  float4x4 m={s[0],s[1],s[2],s[3]}; m=transpose(m); s[0]=m[0];s[1]=m[1];s[2]=m[2];s[3]=m[3]; // from here on: segment, edges 0..3
  float A0=r3v.z,B0=r4v.y,A1=r5v.x,B1=r5v.w,A2=r6v.z,B2=r7v.y, strong=r0v.y>3;
#endif
  float4 Yi=tabA[r3v.x], Y0=tabA[A0], ab={Yi.x,tabB[r3v.w].x,Y0.x,tabB[B0].x};
  float4 T1={Y0.y,Yi.yyy},T2={Y0.z,Yi.zzz},T3={Y0.w,Yi.www};
  float at=i*16+DIR*8;
  EX4(at,outL,CODE(s[0],T1,T2,T3),ab,CODE(s[1],T1,T2,T3),ab) EX4(at+4,outL,CODE(s[2],T1,T2,T3),ab,CODE(s[3],T1,T2,T3),ab)
  float4 e0v={s[0].x,s[1].x,s[2].x,s[3].x}, e2v={s[0].z,s[1].z,s[2].z,s[3].z};
  float4 U0=tabA[A1],Ui=tabA[r4v.z],V0=tabA[A2],Vi=tabA[r6v.x];
  float4 cb0=CODE(e0v,U0.y,U0.z,U0.w), cr0=CODE(e0v,V0.y,V0.z,V0.w); if(strong>0){ cb0=255; cr0=255; }
  EX4(at,outC,cb0,CODE(e2v,Ui.y,Ui.z,Ui.w),cr0,CODE(e2v,Vi.y,Vi.z,Vi.w))
  float4 c0v={U0.x,tabB[B1].x,V0.x,tabB[B2].x}, civ={Ui.x,tabB[r5v.y].x,Vi.x,tabB[r6v.w].x}, zero=0;
  EX4(at+4,outC,c0v,civ,zero,zero)
}
