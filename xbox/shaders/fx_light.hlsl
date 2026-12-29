// build: vs ps
// Added over the hulls near a blast for the few frames that it is bright.
float4 gClip[4]  : register(c0);
float4 gWorld[3] : register(c4);
float4 gL  : register(c2);          // flash, camera relative; w softening radius squared
float4 gLC : register(c3);
sampler2D gAlbedo : register(s0);
struct VO { float4 h : POSITION; float4 w : TEXCOORD0; float3 n : TEXCOORD1; float2 uv : TEXCOORD2; };
VO vs(float4 p : POSITION, float3 n : NORMAL, float2 uv : TEXCOORD0) {
    float4 o1 = float4(p.xyz * 1.4, 1), w = float4(dot(gWorld[0], o1), dot(gWorld[1], o1), dot(gWorld[2], o1), 1); VO o;
    o.h = float4(dot(gClip[0], w), dot(gClip[1], w), dot(gClip[2], w) * 1.0015, dot(gClip[3], w)); o.w = float4(w.xyz, p.w); o.n = float3(dot(gWorld[0].xyz, n), dot(gWorld[1].xyz, n), dot(gWorld[2].xyz, n)); o.uv = uv; return o;
}
float4 ps(float4 w : TEXCOORD0, float3 n : TEXCOORD1, float2 uv : TEXCOORD2) : COLOR0 {
    float3 l = gL.xyz - w.xyz; float d2 = dot(l, l); return float4(tex2D(gAlbedo, uv).rgb * gLC.rgb * (w.w * saturate(dot(normalize(n), l) * rsqrt(d2)) / (d2 + gL.w)), 0);
}
