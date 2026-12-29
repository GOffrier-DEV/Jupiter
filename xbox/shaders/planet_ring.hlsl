// build: vs ps
// Jupiter's ring: radial profile with mips, planet shadow, and grain that breaks the sheet into rubble near the eye and averages out by itself far away.
float4 gClip[4]  : register(c0);
float4 gPlanet   : register(c4);
float4 gTurn     : register(c5);    // cos, sin: turns the mesh so that its first vertex points away from the eye
float4 gRim      : register(c6);
float4 gSun      : register(c0);
float4 gSunColor : register(c1);
float4 gEye      : register(c2);
sampler2D gRing  : register(s0);    // rgb colour, a optical depth
sampler2D gGrain : register(s1);    // DXT5A, tiles, mean .5
struct VO { float4 p : POSITION; float3 o : TEXCOORD0; };
VO vs(float3 a : POSITION) {
    float q = lerp(gRim.x, gRim.y, a.z); float3 o = float3(a.x * gTurn.x - a.y * gTurn.y, 0, a.x * gTurn.y + a.y * gTurn.x) * q;
    VO r; float4 w = float4(o * gPlanet.w + gPlanet.xyz, 1);
    r.p = float4(dot(gClip[0], w), dot(gClip[1], w), dot(gClip[2], w), dot(gClip[3], w)); r.o = o; return r;
}
float4 ps(float3 q : TEXCOORD0) : COLOR0 {
    float3 rd = normalize(q - gEye.xyz), L = gSun.xyz; float r = length(q.xz);
    float4 t = tex2D(gRing, float2(r * .97087 - 1.28155, .5));
    float a = tex2D(gGrain, q.xz * 1.7).r, b = tex2D(gGrain, q.zx * 6.3 + .4).r, c = tex2D(gGrain, q.xz * 23 + .7).r;
    float slant = 1 / max(abs(rd.y), .10), clump = saturate(1 + (b - .5) * 1.1 + (c - .5) * 1.5);
    float d = 1 - exp(-t.a * .55 * slant * clump);
    float s = dot(q, L), lit = s < 0 ? smoothstep(.98, 1.03, length(q - L * s)) : 1, f = saturate(dot(rd, L)); f *= f;
    float shade = (.35 + 1.5 * f * f * f) * (.55 * (1 + (a - .5) * .9)) * (1 + (b - .5) * .8 + (c - .5) * 1.0);
    return float4(t.rgb * gSunColor.rgb * (lit * max(shade, 0) * d), d);
}
