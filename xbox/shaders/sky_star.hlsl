// build: vs:STREAK=0 vs_jump:STREAK=1 ps:STREAK=0
// Stars and far flashes: one record per star, expanded to a quad here. The profile keeps its total light within 3% wherever it falls between
// pixel centres (measured offline), so slow drift neither flickers nor needs temporal AA. In a jump the quad stretches along the true screen motion.
float4 gClip[4] : register(c0);
float4 gPrev[3] : register(c4);     // rows x, y, w of the clip matrix one frame earlier; w = camera movement
float4 gHalf    : register(c7);     // half screen in pixels, 1 / half screen
float4 gStreak  : register(c8);     // x streak strength, y longest streak in pixels, z dimmest streak worth drawing
struct VO { float4 p : POSITION; float3 q : TEXCOORD0; float3 c : TEXCOORD1; };
VO vs(int i : INDEX) {
    float star = floor((i + .5) * .25), k = i - star * 4; float4 d, col;
    asm { vfetch d, star, position0 };
    asm { vfetch col, star, texcoord0 };
    float R = d.w * 8, w = dot(gClip[3].xyz, d.xyz); float2 c = float2(k == 1 || k == 2 ? 1 : -1, k >= 2 ? 1 : -1);
    float2 a = float2(dot(gClip[0].xyz, d.xyz), dot(gClip[1].xyz, d.xyz)) / w * gHalf.xy; VO o;
#if STREAK
    float4 e = float4(d.xyz, w); float pw = dot(gPrev[2], e); float2 b = float2(dot(gPrev[0], e), dot(gPrev[1], e)) / pw * gHalf.xy;
    float2 m = (a - b) * (pw > .1 ? gStreak.x : 0); float full = length(m), len = min(full, gStreak.y);
    float2 u = full > .01 ? m / max(full, .01) : float2(1, 0);
    col.rgb *= pow(1 + 1.1 * len / R, -.8);                                             // light spreads along the streak
    bool gone = w < .05 || max(col.r, max(col.g, col.b)) < gStreak.z * gStreak.x;
    o.q = float3(c.x * (len * .5 / R + 1), c.y, len * .5 / R);
    a += (u * o.q.x + float2(-u.y, u.x) * c.y) * R - u * (len * .5);
#else
    bool gone = w < .05; o.q = float3(c, 0); a += c * R;
#endif
    o.p = gone ? float4(2, 2, 0, 1) : float4(a * gHalf.zw, 0, 1); o.c = col.rgb; return o;
}
float4 ps(float3 q : TEXCOORD0, float3 c : TEXCOORD1) : COLOR0 {
    float2 d = float2(max(abs(q.x) - q.z, 0), q.y); float k = saturate(1 - dot(d, d));
    return float4(c * (k * k * k), 0);
}
