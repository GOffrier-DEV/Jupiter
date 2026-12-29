// build: vs ps_dust:DUST=1 ps_fire:FIRE=1 ps_flash:FLASH=1 ps_jet:JET=1 ps_streak:STREAK=1
// The few cards: dust and burning gas from the offline simulations, the flash, venting gas, tracer rounds.
#ifndef DUST
#define DUST 0
#endif
#ifndef FIRE
#define FIRE 0
#endif
#ifndef FLASH
#define FLASH 0
#endif
#ifndef JET
#define JET 0
#endif
#ifndef STREAK
#define STREAK 0
#endif
float4 gClip[4] : register(c0);
float4 gGrid    : register(c4);     // cells per side, 1 / cells, last frame
float4 gSunC    : register(c1);     // pixel constants
float4 gAmb     : register(c2);     // planetshine
sampler2D gA : register(s0);
sampler2D gB : register(s1);
struct VO { float4 h : POSITION; float4 uv : TEXCOORD0; float4 c : TEXCOORD1; float4 l : TEXCOORD2; float4 q : TEXCOORD3; };
VO vs(int i : INDEX) {
    int inst = i / 4; float k = i - inst * 4; float4 cp, cx, cy, cc, cl;
    asm {
        vfetch cp, inst, position0
        vfetch cx, inst, texcoord0
        vfetch cy, inst, texcoord1
        vfetch cc, inst, texcoord2
        vfetch cl, inst, texcoord3
    };
    float2 s = float2(k > .5 && k < 2.5 ? 1 : -1, k < 1.5 ? -1 : 1); float4 w = float4(cp.xyz + cx.xyz * s.x + cy.xyz * s.y, 1); VO o;
    o.h = float4(dot(gClip[0], w), dot(gClip[1], w), dot(gClip[2], w), dot(gClip[3], w));
    float2 uv = float2(s.x, -s.y) * .492 + .5; float f = min(cp.w, gGrid.z), f0 = floor(f), f1 = min(f0 + 1, gGrid.z), r0 = floor(f0 * gGrid.y), r1 = floor(f1 * gGrid.y);
    o.uv = float4((uv + float2(f0 - r0 * gGrid.x, r0)) * gGrid.y, (uv + float2(f1 - r1 * gGrid.x, r1)) * gGrid.y); o.c = cc; o.l = cl; o.q = float4(s, f - f0, cx.w); return o;
}
float4 ps(float4 c : TEXCOORD1, float4 q : TEXCOORD3
#if !JET && !STREAK
    , float4 uv : TEXCOORD0
#endif
#if !FLASH && !STREAK
    , float4 l : TEXCOORD2
#endif
    ) : COLOR0 {
#if DUST    // c.rgb albedo times how much sun gets here, c.a cover; l sun in card axes, w fire inside the cloud
    float4 a = lerp(tex2D(gA, uv.xy), tex2D(gA, uv.zw), q.z); float3 b = lerp(tex2D(gB, uv.xy).rgb, tex2D(gB, uv.zw).rgb, q.z), p = max(l.xyz, 0), n = max(-l.xyz, 0);
    float A = saturate(a.a * c.a), lit = dot(a.rgb, p * p) + dot(b, n * n);
    return float4((c.rgb * gSunC.rgb * (lit * lit * 1.25) + gAmb.rgb + float3(1, .30, .06) * (l.w * a.a * a.a)) * A, A);
#elif FIRE  // c.a strength, c.rgb soot
    float4 a = lerp(tex2D(gA, uv.xy), tex2D(gA, uv.zw), q.z); float h = a.a * a.a * c.a, A = a.r * .75 * c.a, lit = max(l.x, 0) * a.g + abs(l.z) * a.b * .6 + max(-l.x, 0) * (1.2 - a.g) * .7;
    return float4(float3(h * 1.05 + .10 * a.a * c.a, h * h * .62, h * h * h * .34) * (1.5 + 9 * h) * l.w + c.rgb * gSunC.rgb * (lit * A), A);
#elif FLASH
    float a = tex2D(gA, uv.xy).a, d = saturate(1 - dot(q.xy, q.xy)); d *= d; return float4(c.rgb * (a * a * c.a * d + d * d * d * d * d * d * d * d), 0);
#elif JET   // l.x scroll, l.y seed: gas streaming straight out of a hole, thinner as it spreads
    float y = q.y * .5 + .5, w = .05 + .95 * y, s = q.x / w, e = saturate(1 - s * s), n = tex2D(gA, float2(s * .34 + l.y, y * .55 - l.x)).r * tex2D(gA, float2(s * .57 - l.y, y * .9 - l.x * 1.7)).r;
    float A = saturate(e * e * (n * 1.6 + .10) * c.a * (.05 / (w * w + .07)) * (1 - y)); return float4((c.rgb * gSunC.rgb + gAmb.rgb) * A, A * .6);
#else
    float y = 1 - q.y * q.y; return float4(c.rgb * (y * y * saturate((q.x + 1) * .8) * saturate((1 - q.x) * 6)), 0);
#endif
}
