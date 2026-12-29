// build: vs ps
// The glare of one lamp: a hot core and a thin halo, facing the camera.
float4 gClip[4] : register(c0);
float4 gPos     : register(c4);     // lamp - camera, half size
float4 gR       : register(c5);
float4 gU       : register(c6);
float4 gColor   : register(c2);
struct VO { float4 h : POSITION; float2 q : TEXCOORD0; };
VO vs(int i : INDEX) {
    float2 q = float2(i == 1 || i == 2 ? 1 : -1, i > 1 ? 1 : -1); float4 w = float4(gPos.xyz + (gR.xyz * q.x + gU.xyz * q.y) * gPos.w, 1);
    VO o; o.h = float4(dot(gClip[0], w), dot(gClip[1], w), dot(gClip[2], w), dot(gClip[3], w)); o.q = q; return o;
}
float4 ps(float2 q : TEXCOORD0) : COLOR0 {
    float d = dot(q, q), e = saturate(1 - d); return float4(gColor.rgb * (6 * exp(-d * 260) + e * e * .055 / (d * 14 + .10)), 0);
}
