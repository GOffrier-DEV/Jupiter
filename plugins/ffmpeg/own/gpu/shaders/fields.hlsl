// Interlaced streams keep every picture twice: as a frame and as two fields of half the height, all with their borders.
// weave: two fields -> frame. split: frame -> the field Size.w (0 top, 1 bottom). One vertex = 4 columns x 2 texel rows of the TARGET.
// List (vf0), 2 dwords, made once: element | s16 x, texel row. Size: luma width, chroma width, texel rows of the target without border.
// Luma has 4 texel rows of border; chroma 5 and is shifted by 2 columns, in both shapes. s0, s1: top and bottom field, or the frame in both.
#include "common.hlsl"
sampler vfL:register(vf0); sampler2D A:register(s0); sampler2D B:register(s1); float4 outY:register(c0); float4 outC:register(c1); float4 Size:register(c2);
#define ENTRY float4 e,p; asm{ vfetch_full e,i,vfL,DataFormat=FMT_32,NumFormat=integer,Stride=2,PrefetchCount=2 \
    vfetch_mini p,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Offset=1 };
float2 at(float x,float y){ return float2(x,y)+.5; }
float4 lumaSplit(float x,float y){ float r=clamp(y-4,0,Size.z-1); float2 u=at(x,2*r+4),w=at(x,2*r+5); float4 a,b; TF(a,u,A,0,0) TF(b,w,A,0,0) float4 v=Size.w>0?float4(a.yw,b.yw):float4(a.xz,b.xz); if(y<4)v=v.xxxx; if(y>Size.z+3)v=v.wwww; return v; }
float4 lumaWeave(float x,float y){ float r=clamp(y-4,0,Size.z-1), h=floor(r*.5), odd=r-2*h; float2 u=at(x,h+4); float4 a,b; TF(a,u,A,0,0) TF(b,u,B,0,0) float4 v=odd>0?float4(a.z,b.z,a.w,b.w):float4(a.x,b.x,a.y,b.y); if(y<4)v=v.xxxx; if(y>Size.z+3)v=v.wwww; return v; }
float4 chromaSplit(float x,float y){ x=clamp(x,2,Size.y+1); float r=clamp(y-5,0,Size.z-1); float2 u=at(x,2*r+5),w=at(x,2*r+6); float4 a,b; TF(a,u,A,0,0) TF(b,w,A,0,0) float4 v=Size.w>0?float4(a.y,b.y,a.w,b.w):float4(a.x,b.x,a.z,b.z); if(y<5)v=v.xxzz; if(y>Size.z+4)v=v.yyww; return v; }
float4 chromaWeave(float x,float y){ x=clamp(x,2,Size.y+1); float r=clamp(y-5,0,Size.z-1), h=floor(r*.5), odd=r-2*h; float2 u=at(x,h+5); float4 a,b; TF(a,u,A,0,0) TF(b,u,B,0,0) float4 v=odd>0?float4(a.y,b.y,a.w,b.w):float4(a.x,b.x,a.z,b.z); if(y<5)v=v.xxzz; if(y>Size.z+4)v=v.yyww; return v; }
#define EIGHT(f,strm) { float4 a0v=f(p.x,p.y),a1v=f(p.x+1,p.y),a2v=f(p.x+2,p.y),a3v=f(p.x+3,p.y),b0v=f(p.x,p.y+1),b1v=f(p.x+1,p.y+1),b2v=f(p.x+2,p.y+1),b3v=f(p.x+3,p.y+1); EX8(e.x,strm,a0v,a1v,a2v,a3v,b0v,b1v,b2v,b3v) }
void splitY(float i:INDEX){ ENTRY EIGHT(lumaSplit,outY) }
void weaveY(float i:INDEX){ ENTRY EIGHT(lumaWeave,outY) }
void splitC(float i:INDEX){ ENTRY EIGHT(chromaSplit,outC) }
void weaveC(float i:INDEX){ ENTRY EIGHT(chromaWeave,outC) }
