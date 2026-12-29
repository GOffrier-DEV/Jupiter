// build: vs vs_hot:HOT=1 ps
// Grit: thousands of specks on straight lines, each as long as a film shutter would draw it. HOT: molten flecks that cool to red.
#ifndef HOT
#define HOT 0
#endif
float4 gClip[4] : register(c0);
float4 gO       : register(c4);
float4 gX       : register(c5);     // w seconds since
float4 gY       : register(c6);     // w brightness left
float4 gZ       : register(c7);     // w shutter, seconds
float4 gJ       : register(c8);
float4 gSunV    : register(c9);
float4 gLight   : register(c10);
float4 gLightC  : register(c11);
float4 gV       : register(c12);    // the wreck's own drift; w tan(half fov)
float4 gSunC    : register(c13);    // w sizes, relative
struct VO { float4 h : POSITION; float4 c : COLOR0; };
VO vs(int i : INDEX) {
    int inst = i / 4; float k = i - inst * 4; float4 ra, rb;
    asm {
        vfetch ra, inst, position0
        vfetch rb, inst, texcoord0
    };
    float r1 = ra.w, r2 = rb.w, t = gX.w; float3 vel = rb.xyz * 5; vel *= lerp(.45, 1.9, smoothstep(-.3, .95, dot(normalize(vel), gJ.xyz)));
    float3 q = ra.xyz * .5 + vel * t, d = gO.w * float3(dot(gX.xyz, q), dot(gY.xyz, q), dot(gZ.xyz, q)), v = gO.w * float3(dot(gX.xyz, vel), dot(gY.xyz, vel), dot(gZ.xyz, vel)) + gV.xyz;
    float4 w = float4(gO.xyz + d, 1), u = float4(w.xyz - v * gZ.w, 1);
    float3 A = float3(dot(gClip[0], w), dot(gClip[1], w), dot(gClip[3], w)), B = float3(dot(gClip[0], u), dot(gClip[1], u), dot(gClip[3], u)); float z = dot(gClip[2], w);
    float2 e = A.xy / A.z, g = B.xy / B.z, s = (e - g) * float2(1.7778, 1); float len = min(length(s), .035), px = 1.0 / 720;                                  // half a pixel
    s = len > 1e-5 ? normalize(s) : float2(1, 0); g = e - s * len / float2(1.7778, 1); float size = gO.w * gSunC.w * (HOT ? .0011 : .0010) * (.5 + 1.8 * r1 * r1 * r1) / (A.z * gV.w), wide = clamp(size, px, 2.2 * px);
    float2 n = float2(-s.y, s.x) * wide; float2 c = (k > .5 && k < 2.5) ? e + s * wide / float2(1.7778, 1) : g - s * wide / float2(1.7778, 1);
    c += (k < 1.5 ? n : -n) / float2(1.7778, 1); VO o; o.h = A.z > .02 && B.z > .02 ? float4(c * A.z, z, A.z) : float4(2, 2, 2, 1);
    float cover = saturate(size / px) * lerp(1, wide * 2 / (len + wide * 2), .65) * gY.w;
#if HOT
    float T = (1.10 - .30 * r2) * exp(-t * (.40 + 1.7 * r1)); o.c = float4(float3(T, T * T * (.16 + .46 * T), T * T * T * T * .42) * (T * T * 16 * cover), 0);
#else
    float side = dot(d, gSunV.xyz) / gO.w, sh = lerp(saturate(.40 + side * 4.5), 1, saturate(t * .30)) * gJ.w, f = sin(t * (1 + 9 * r2) + r1 * 50) * .5 + .5, f4 = f * f * f * f;
    float3 l = gLight.xyz - w.xyz; o.c = float4(gSunC.rgb * (sh * (.012 + .19 * f * f * (.25 + r2) + (r1 > .72 ? 1.1 * f4 * f4 * f4 : 0))) + gLightC.rgb * (.022 / (dot(l, l) + gLight.w)), 1) * cover;
#endif
    return o;
}
float4 ps(float4 c : COLOR0) : COLOR0 { return c; }
