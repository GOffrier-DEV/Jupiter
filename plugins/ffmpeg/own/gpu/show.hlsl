// Shows a finished picture. Luma texel: 4 lines of one column (x = upper), 4 texel rows of border above. Chroma texel: Cb line 2j, Cb 2j+1,
// Cr 2j, Cr 2j+1, shifted by 2 columns and 5 texel rows. Across the hardware filters, down the shader does.
// The hardware filter cuts its weights to 6 bits, and the place comes out up to about 1/1000 texel off: the centre of a texel then lies a little before itself and 1/64 of the neighbour is mixed in (up to 14 of 255 in a colour).
// Half a step of the filter on every place makes rounding out of the cutting: exact at the centres, the smallest error between them. A factor on the size cannot do that: nothing at the left edge, too much at the right one
#ifndef STEP
#define STEP (1/128.)
#endif
sampler2D Y:register(s0); sampler2D C:register(s1); float4 SizeY:register(c0); /* 1 / width, 1 / height of the luma texture, of the chroma texture */ float4 Range:register(c1); /* first, last column and line of the picture (clamp) */ float4 M[3]:register(c2);
void vertex(float2 p:POSITION, float2 t:TEXCOORD0, out float4 o:POSITION, out float2 u:TEXCOORD0){ o=float4(p,0,1); u=t; }
float line4(float x,float l){ float r=floor(l*.25), k=l-4*r; float4 v=tex2Dlod(Y,float4((x+STEP)*SizeY.x,(r+(4.5+STEP))*SizeY.y,0,0)); return dot(v,float4(0,1,2,3)==k); }
float2 lineC(float x,float l){ float r=floor(l*.5), k=l-2*r; float4 v=tex2Dlod(C,float4((x+(2+STEP))*SizeY.z,(r+(5.5+STEP))*SizeY.w,0,0)); return k>0?v.yw:v.xz; }
float4 pixel(float2 u:TEXCOORD0):COLOR
{
  float x=clamp(u.x,Range.x+.5,Range.y+.5), y=clamp(u.y,Range.z+.5,Range.w+.5)-.5, y0=floor(y); float a=lerp(line4(x,y0),line4(x,y0+1),y-y0);
  float cx=min(x*.5+.25,Range.y*.5), cy=clamp(y*.5-.25,Range.z*.5,Range.w*.5-.5) /* no chroma from outside the picture: hidden lines below 1080, hidden columns */, c0v=floor(cy); float2 c=lerp(lineC(cx,c0v),lineC(cx,c0v+1),cy-c0v);
  float4 q=float4(a,c,1); return float4(dot(q,M[0]),dot(q,M[1]),dot(q,M[2]),1);
}
// tests: 1 the coordinates, 2 the first three lines of a luma texel, unfiltered place
float4 where(float2 u:TEXCOORD0):COLOR { return float4(floor(u.x*.25)/255,floor(u.y*.25)/255,0,1); }
float4 raw(float2 u:TEXCOORD0):COLOR { return float4(tex2Dlod(Y,float4((u.x+STEP)*SizeY.x,(floor(u.y*.25)+(4.5+STEP))*SizeY.y,0,0)).xyz,1); }
