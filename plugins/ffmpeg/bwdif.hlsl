// Interlaced films: the missing lines of a picture are made with bwdif (bwdif_core.hlsl) and written by vertex shaders straight into memory, one vertex per 4 samples, without a render target. The pixel shaders
// at the end draw the picture out of its own lines and the made ones. P: the lines that are missing, 0 = 0, 2, 4 ..., 1 = 1, 3, 5 ...
#ifndef P
#define P 0
#endif
#ifndef INNER
#define INNER 0      // 1: the rows that are far enough from the top and the bottom, nearly all: see bwdif_core.hlsl
#endif
#include "bwdif_core.hlsl"
#define TF(dst,uv,s,ox,oy) asm{ tfetch2D dst, uv, s, UnnormalizedTextureCoords=true, MagFilter=point, MinFilter=point, MipFilter=point, AnisoFilter=disabled, UseComputedLOD=false, OffsetX=ox, OffsetY=oy };
static float4 K01 = { 0, 1, 0, 0 };
#define PUT(adr,strm,a) { float4 e_a=a; float e_i=adr; asm{ alloc export=1 \
 mad eA, e_i, K01, strm \
 mov eM0, e_a }; }
sampler2D Cur : register(s0), Prev : register(s1), Next : register(s2), Other : register(s3);      // the picture, its neighbours, and the neighbour whose field lies around the missing one together with the picture's: the previous one for the first field, the next one for the second
float4 gOut : register(c0);      // where the export goes
float4 gFrom : register(c1);     // texels per row, 1 / that, first texel and first line of the source
float4 gTo : register(c2);       // first element, elements per row, first missing line, height of the plane
float4 gHow : register(c3);      // 1: no neighbour, texels per line of the source, nothing, the first row that is made
#define PLACE const float turn = floor((i + .5) * gFrom.y), x = i - turn * gFrom.x + .5, row = turn + gHow.w;

// ---- pictures of the CPU: a texel is 4 samples of one line, a row of texels holds two lines
#if INNER
#define INSIDE(y) (y)
#else
#define INSIDE(y) clamp(y, 0, gTo.w - 1)
#endif
float2 spot(float x, float y) { const float l = INSIDE(y) + gFrom.w, r = floor(l * .5); return float2(x + (l - 2 * r) * gHow.y, r + .5); }
#define PLANAR(o,n) float4 o; { float4 cc, e, q_m3, q_p3, q_pc, q_pe, nc, ne, q_a0, q_b0, am2, bm2, ap2, bp2, am4, bm4, ap4, bp4; TF(cc,q_m1,Cur,n,0) TF(e,q_p1,Cur,n,0) TF(q_m3,q_m3u,Cur,n,0) TF(q_p3,q_p3u,Cur,n,0) TF(q_pc,q_m1,Prev,n,0) TF(q_pe,q_p1,Prev,n,0) TF(nc,q_m1,Next,n,0) TF(ne,q_p1,Next,n,0) \
    TF(q_a0,q_z0,Cur,n,0) TF(am2,q_m2,Cur,n,0) TF(ap2,q_p2,Cur,n,0) TF(am4,q_m4,Cur,n,0) TF(ap4,q_p4,Cur,n,0) TF(q_b0,q_z0,Other,n,0) TF(bm2,q_m2,Other,n,0) TF(bp2,q_p2,Other,n,0) TF(bm4,q_m4,Other,n,0) TF(bp4,q_p4,Other,n,0) \
    o = bwdif(y, gTo.w, gHow.x, cc, e, q_m3, q_p3, q_pc, q_pe, nc, ne, q_a0, q_b0, am2, bm2, ap2, bp2, am4, bm4, ap4, bp4); }
void planar(float i : INDEX)
{
    PLACE const float y = 2 * row + gTo.z, s = x + gFrom.z; float2 q_z0 = spot(s, y), q_m1 = spot(s, y - 1), q_p1 = spot(s, y + 1), q_m2 = spot(s, y - 2), q_p2 = spot(s, y + 2), q_m3u = spot(s, y - 3), q_p3u = spot(s, y + 3), q_m4 = spot(s, y - 4), q_p4 = spot(s, y + 4);
    PLANAR(o,0) PUT(gTo.x + row * gTo.y + x - .5, gOut, o)
}

// ---- pictures of the H.264 decoder on the GPU: a texel of luma is 4 lines of one column (4 rows of border above), one of chroma is Cb line 2j, 2j + 1, Cr 2j, 2j + 1 (2 columns and 5 rows of border). A made texel holds the next 4 missing lines of a column: luma 8r + P + 0, 2, 4, 6; chroma Cb 4r + P, + 2, Cr the same
#if P
#define MISS(v) v.yw
#define KEPT(v) v.xz
#else
#define MISS(v) v.xz
#define KEPT(v) v.yw
#endif
#define FOUR(s,n) float4 q_r0, q_r1, q_r2, q_r3; TF(q_r0,u,s,n,-1) TF(q_r1,u,s,n,0) TF(q_r2,u,s,n,1) TF(q_r3,u,s,n,2)
#define AROUND4 const float4 lo = float4(MISS(q_r0), MISS(q_r1)), hi = float4(MISS(q_r2), MISS(q_r3));
#define SIDES4 const float4 l = float4(KEPT(q_r0), KEPT(q_r1)), g = float4(KEPT(q_r2), KEPT(q_r3));
#if P
#define UP4 float4(l.zw, g.xy)
#define DOWN4 float4(l.w, g.xyz)
#define UP43 float4(l.yzw, g.x)
#define DOWN43 g
#else
#define UP4 float4(l.yzw, g.x)
#define DOWN4 float4(l.zw, g.xy)
#define UP43 l
#define DOWN43 float4(l.w, g.xyz)
#endif
#define LUMA(o,n) float4 o; { float4 cc, e, q_m3, q_p3, q_pc, q_pe, nc, ne, q_a0, q_b0, am2, bm2, ap2, bp2, am4, bm4, ap4, bp4; \
    { FOUR(Cur,n) AROUND4 SIDES4 cc = UP4; e = DOWN4; q_m3 = UP43; q_p3 = DOWN43; am4 = lo; am2 = float4(lo.yzw, hi.x); q_a0 = float4(lo.zw, hi.xy); ap2 = float4(lo.w, hi.xyz); ap4 = hi; } \
    { FOUR(Other,n) AROUND4 bm4 = lo; bm2 = float4(lo.yzw, hi.x); q_b0 = float4(lo.zw, hi.xy); bp2 = float4(lo.w, hi.xyz); bp4 = hi; } \
    { FOUR(Prev,n) SIDES4 q_pc = UP4; q_pe = DOWN4; } { FOUR(Next,n) SIDES4 nc = UP4; ne = DOWN4; } o = bwdif(ys, gTo.w, gHow.x, cc, e, q_m3, q_p3, q_pc, q_pe, nc, ne, q_a0, q_b0, am2, bm2, ap2, bp2, am4, bm4, ap4, bp4); }
void luma(float i : INDEX)
{
    PLACE const float4 ys = 8 * row + P + float4(0, 2, 4, 6); float2 u = float2(x, 2 * row + 4.5); LUMA(o,0) PUT(gTo.x + row * gTo.y + x - .5, gOut, o)
}
#define SIX(s,n) float4 q_r0, q_r1, q_r2, q_r3, q_r4, q_r5; TF(q_r0,u,s,n,-2) TF(q_r1,u,s,n,-1) TF(q_r2,u,s,n,0) TF(q_r3,u,s,n,1) TF(q_r4,u,s,n,2) TF(q_r5,u,s,n,3)
#define TWO(H,a,b) float4(H(a).x, H(b).x, H(a).y, H(b).y)
#if P
#define UP2 TWO(KEPT,q_r2,q_r3)
#define DOWN2 TWO(KEPT,q_r3,q_r4)
#define UP23 TWO(KEPT,q_r1,q_r2)
#define DOWN23 TWO(KEPT,q_r4,q_r5)
#else
#define UP2 TWO(KEPT,q_r1,q_r2)
#define DOWN2 TWO(KEPT,q_r2,q_r3)
#define UP23 TWO(KEPT,q_r0,q_r1)
#define DOWN23 TWO(KEPT,q_r3,q_r4)
#endif
#define CHROMA(o,n) float4 o; { float4 cc, e, q_m3, q_p3, q_pc, q_pe, nc, ne, q_a0, q_b0, am2, bm2, ap2, bp2, am4, bm4, ap4, bp4; \
    { SIX(Cur,n) cc = UP2; e = DOWN2; q_m3 = UP23; q_p3 = DOWN23; am4 = TWO(MISS,q_r0,q_r1); am2 = TWO(MISS,q_r1,q_r2); q_a0 = TWO(MISS,q_r2,q_r3); ap2 = TWO(MISS,q_r3,q_r4); ap4 = TWO(MISS,q_r4,q_r5); } \
    { SIX(Other,n) bm4 = TWO(MISS,q_r0,q_r1); bm2 = TWO(MISS,q_r1,q_r2); q_b0 = TWO(MISS,q_r2,q_r3); bp2 = TWO(MISS,q_r3,q_r4); bp4 = TWO(MISS,q_r4,q_r5); } \
    { SIX(Prev,n) q_pc = UP2; q_pe = DOWN2; } { SIX(Next,n) nc = UP2; ne = DOWN2; } o = bwdif(ys, gTo.w, gHow.x, cc, e, q_m3, q_p3, q_pc, q_pe, nc, ne, q_a0, q_b0, am2, bm2, ap2, bp2, am4, bm4, ap4, bp4); }
void chroma(float i : INDEX)
{
    PLACE const float4 ys = 4 * row + P + float4(0, 2, 0, 2); float2 u = float2(x + 2, 2 * row + 5.5); CHROMA(o,0) PUT(gTo.x + row * gTo.y + x - .5, gOut, o)
}

// ---- drawing
float4 nothing() : COLOR0 { return 0; }
float4 gSize : register(c0), gLuma : register(c1), gM[3] : register(c2), gMade : register(c5), gRest : register(c6), gPart : register(c7);
// y: place in lines, centres at whole numbers; kept, made: the two lines around it, one of each kind; returns the share of the made one. first: the first line that is there
float lines(float y, float first, out float kept, out float made) { const float i = floor(y), f = y - i, odd = i - 2 * floor(i * .5), is = odd == first; kept = is > 0 ? i : i + 1; made = is > 0 ? i + 1 : i; return is > 0 ? f : 1 - f; }
// as film.hlsl. gSize, gLuma: the same; gMade: 1 / bytes per row, 1 / rows of the made lines, their first chroma row, first line that is there
sampler2D gPic : register(s0), gNew : register(s1);
float at(float x, float y) { const float r = floor(y * .5), odd = y - 2 * r; return tex2Dlod(gPic, float4((x + odd * gSize.z + .5) * gSize.x, (r + .5) * gSize.y, 0, 0)).r; }
float made(float x, float y, float row) { return tex2Dlod(gNew, float4((x + .5) * gMade.x, (row + floor(y * .5) + .5) * gMade.y, 0, 0)).r; }
float soft(float2 p, float2 n, float x0, float y0, float row)
{
    p = clamp(p, 0, n - 1); const float i = floor(p.x), f = p.x - i, a = i + x0, b = min(i + 1, n.x - 1) + x0; float k, m; const float w = lines(p.y, gMade.w, k, m); k = min(k, n.y - 1);
    return lerp(lerp(at(a, k + y0), at(b, k + y0), f), lerp(made(a, m, row), made(b, m, row), f), w);
}
float4 planarOut(float2 uv : TEXCOORD0) : COLOR0
{
    const float2 p = uv * gLuma.xy - .5, c = float2((p.x) * .5 * (gLuma.z * 2 / gLuma.x), (p.y + .5) * gLuma.w / gLuma.y - .5);
    const float4 v = float4(soft(p, gLuma.xy, 0, 0, 0), soft(c, gLuma.zw, 0, gSize.w, gMade.z), soft(c, gLuma.zw, gSize.z * .5, gSize.w, gMade.z), 1); return float4(dot(v, gM[0]), dot(v, gM[1]), dot(v, gM[2]), 1);
}
// The hardware filter cuts its weights to 6 bits, and the place comes out up to about 1/1000 texel off: the centre of a texel then lies a little before itself and 1/64 of the neighbour is mixed in (up to 14 of 255 in a colour).
// Half a step of the filter on every place makes rounding out of the cutting: exact at the centres, the smallest error between them. A factor on the size cannot do that: nothing at the left edge, too much at the right one
#ifndef STEP
#define STEP (1/128.)
#endif
// H.264. gSize: 1 / size of the two textures; gLuma: first and last column and line; gMade: 1 / size of the two made ones; gRest: first line that is there, last chroma line; gPart: the part of the picture that is shown
sampler2D gY : register(s0), gC : register(s1), gNewY : register(s2), gNewC : register(s3);
float4 tallOut(float2 uv : TEXCOORD0) : COLOR0
{
    const float2 q = gPart.xy + uv * gPart.zw; const float x = clamp(q.x, gLuma.x + .5, gLuma.y + .5), y = clamp(q.y, gLuma.z + .5, gLuma.w + .5) - .5; float k, m; float w = lines(y, gRest.x, k, m); k = min(k, gLuma.w);
    float r = floor(k * .25), n = floor(m * .125); const float a = lerp(dot(tex2Dlod(gY, float4((x + STEP) * gSize.x, (r + (4.5 + STEP)) * gSize.y, 0, 0)), float4(0, 1, 2, 3) == k - 4 * r), dot(tex2Dlod(gNewY, float4((x + STEP) * gMade.x, (n + (.5 + STEP)) * gMade.y, 0, 0)), float4(0, 1, 2, 3) == floor((m - 8 * n) * .5)), w);
    const float cx = min(x * .5 + .25, gLuma.y * .5); w = lines(clamp(y * .5 - .25, 0, gRest.y), gRest.x, k, m); k = min(k, gRest.y); r = floor(k * .5); n = floor(m * .25); const float4 o = tex2Dlod(gC, float4((cx + (2 + STEP)) * gSize.z, (r + (5.5 + STEP)) * gSize.w, 0, 0)), z = tex2Dlod(gNewC, float4((cx + STEP) * gMade.z, (n + (.5 + STEP)) * gMade.w, 0, 0));
    const float4 v = float4(a, lerp(k - 2 * r > 0 ? o.yw : o.xz, m - 4 * n > 1.5 ? z.yw : z.xz, w), 1); return float4(dot(v, gM[0]), dot(v, gM[1]), dot(v, gM[2]), 1);
}

// ---- bob, for comparisons: only the lines of the field that is there, the picture between them by their average. The same constants, nothing made before
void pair(float y, float first, float h, out float a, out float b, out float f) { const float t = max((y - first) * .5, 0), i = floor(t); f = t - i; a = first + 2 * i; b = min(a + 2, first + h - 2); }
float bobbed(float2 p, float2 n, float x0, float y0)
{
    p = clamp(p, 0, n - 1); const float i = floor(p.x), f = p.x - i, a = i + x0, b = min(i + 1, n.x - 1) + x0; float k, m, w; pair(p.y, gMade.w, n.y, k, m, w); k = min(k, m); return lerp(lerp(at(a, k + y0), at(b, k + y0), f), lerp(at(a, m + y0), at(b, m + y0), f), w);
}
float4 planarBob(float2 uv : TEXCOORD0) : COLOR0
{
    const float2 p = uv * gLuma.xy - .5, c = float2((p.x) * .5 * (gLuma.z * 2 / gLuma.x), (p.y + .5) * gLuma.w / gLuma.y - .5);
    const float4 v = float4(bobbed(p, gLuma.xy, 0, 0), bobbed(c, gLuma.zw, 0, gSize.w), bobbed(c, gLuma.zw, gSize.z * .5, gSize.w), 1); return float4(dot(v, gM[0]), dot(v, gM[1]), dot(v, gM[2]), 1);
}
float lumaLine(float x, float l) { const float r = floor(l * .25); return dot(tex2Dlod(gY, float4((x + STEP) * gSize.x, (r + (4.5 + STEP)) * gSize.y, 0, 0)), float4(0, 1, 2, 3) == l - 4 * r); }
float2 chromaLine(float x, float l) { const float r = floor(l * .5); const float4 o = tex2Dlod(gC, float4((x + (2 + STEP)) * gSize.z, (r + (5.5 + STEP)) * gSize.w, 0, 0)); return l - 2 * r > 0 ? o.yw : o.xz; }
float4 tallBob(float2 uv : TEXCOORD0) : COLOR0
{
    const float2 q = gPart.xy + uv * gPart.zw; const float x = clamp(q.x, gLuma.x + .5, gLuma.y + .5), y = clamp(q.y, gLuma.z + .5, gLuma.w + .5) - .5; float k, m, w, i, j, z; pair(y, gRest.x, gLuma.w + 1, k, m, w); pair(clamp(y * .5 - .25, 0, gRest.y), gRest.x, gRest.y + 1, i, j, z); k = min(k, m); i = min(i, j);
    const float cx = min(x * .5 + .25, gLuma.y * .5); const float4 v = float4(lerp(lumaLine(x, k), lumaLine(x, m), w), lerp(chromaLine(cx, i), chromaLine(cx, j), z), 1); return float4(dot(v, gM[0]), dot(v, gM[1]), dot(v, gM[2]), 1);
}
