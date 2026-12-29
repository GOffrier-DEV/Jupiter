// build: vs ps
// Added over a broken hull: the torn end glows and cools, from white through orange to dull red, last of all in the thick frames.
float4 gClip[4]  : register(c0);
float4 gWorld[3] : register(c4);
float4 gCut      : register(c7);    // x where the hull parted, y seconds since, z strength
sampler2D gNoise : register(s0);
struct VO { float4 h : POSITION; float4 q : TEXCOORD0; };
VO vs(float4 p : POSITION) {
    float4 o1 = float4(p.xyz * 1.4, 1), w = float4(dot(gWorld[0], o1), dot(gWorld[1], o1), dot(gWorld[2], o1), 1); VO o;
    o.h = float4(dot(gClip[0], w), dot(gClip[1], w), dot(gClip[2], w) * 1.0015, dot(gClip[3], w)); o.q = float4(o1.xyz, abs(o1.z - gCut.x)); return o;
}
float4 gCool : register(c2);        // x seconds since, y strength
float4 ps(float4 q : TEXCOORD0) : COLOR0 {
    float n = tex2D(gNoise, q.xy * float2(2.3, 1.1) + q.z * .7).r * tex2D(gNoise, q.yx * float2(4.1, 1.7) + q.z).r, T = saturate(1.25 - q.w * (8 + gCool.x * 1.2) + n * .5) * (.35 + 1.1 * n) * exp(-gCool.x * (.07 + .30 * (1 - n))) * gCool.y;
    return float4(float3(T, T * T * (.16 + .46 * T), T * T * T * T * .40) * (T * T * 7), 0);
}
