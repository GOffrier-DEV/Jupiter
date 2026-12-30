// The macroblock above the upper edge, in frames with macroblock pairs. MBS: vertex stream of the H264Mb records, MBW: macroblocks per row.
struct Pair{float field,up,kind;}; // field: this one is in a field pair; up: -1 = none; kind: 0 like above like, 1 field pair below a frame pair, 2 frame macroblock below a field pair
float fieldOf(float m){ float a=m*16; float4 h; asm{ vfetch_full h,a,MBS,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=1,PrefetchCount=1 }; return frac(h.z*(1.0/64))>=.5; }
Pair pairOf(float i)
{
  Pair p; float y=floor(i/MBW+.0001), odd=y-2*floor(y*.5), above=y-odd>=2, at=max(i-(odd+2)*MBW,0), af=fieldOf(at); p.field=fieldOf(i);
  p.kind=(af==p.field)?0:(p.field>0?1:2); p.up=p.field>0?(af>0?i-2*MBW:at+MBW):i-MBW; if(above<=0){ p.up=-1; p.kind=0; }
  if(p.field<=0&&odd>0){ p.up=i-MBW; p.kind=0; } return p;
}
