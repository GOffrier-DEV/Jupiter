// build: vs_rock:ROCK=1 vs_part:PART=1 vs_card:CARD=1 ps_rock:ROCK=1 ps_card:CARD=1 ps_suit:PART=1,SUIT=1 ps_hull:PART=1,HULL=1
// Floating matter, hardware instanced. index = instance * vertices + vertex; both streams are fetched by hand.
// ROCK: object-space normal map, no specular. PART: tangent-space maps, Blinn-Phong and reflections (suits, or wreckage in the ships' trim sheet). CARD: impostor.
float4 gClip[4]  : register(c0);    // rows; positions are camera relative
float4 gBatch    : register(c4);    // vertices per instance, 1 / that
float4 gGlowPos  : register(c5);    // the open wound of the second world - camera
float4 gSunVS    : register(c6);
float4 gSun      : register(c0);    // pixel constants
float4 gSunColor : register(c1);
float4 gGlow     : register(c2);
float4 gSH[3]    : register(c4);    // r,g,b: xyz linear, w constant
sampler2D gColor : register(s0);    // rock, suit, card: DXT5, sqrt of albedo + (normal z | gloss | coverage). hull: DXT1 PWL gamma
sampler2D gNormal : register(s1);   // DXN
sampler2D gGloss : register(s2);    // hull only
samplerCUBE gEnv : register(s4);    // sqrt encoded, range 2, one gloss step per mip

struct VO {
    float4 h : POSITION;
    float4 uv : TEXCOORD0;          // uv, sky visibility, direct sun
#if PART
    float4 n : TEXCOORD1; float4 t : TEXCOORD2; float4 v : TEXCOORD3; float4 k : TEXCOORD4;     // w of n, t, v: glow. k: soot, bare metal, tint
#else
    float4 row0 : TEXCOORD1; float4 row1 : TEXCOORD2; float4 row2 : TEXCOORD3;                       // object to world; w: glow * tint
#endif
};
float4 clipPos(float3 p) { float4 q = float4(p, 1); return float4(dot(gClip[0], q), dot(gClip[1], q), dot(gClip[2], q), dot(gClip[3], q)); }
float3 turn(float4 q, float3 v) { return v + 2 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
float3 glow(float3 p, float k) { float3 g = gGlowPos.xyz - p; float d = dot(g, g); return g * (k * rsqrt(d) / (.15 + d)); }

VO vs(int i : INDEX) {
    int inst = (i + .5) * gBatch.y, vert = i - inst * gBatch.x;
    float4 where, q, prm;           // position + size, rotation, (sunlight past the planet, tint, impostor cell, glow)
    asm {
        vfetch where, inst, texcoord1;
        vfetch q, inst, texcoord2;
        vfetch prm, inst, texcoord3;
    };
    VO o;
#if CARD
    float2 c = float2(vert == 1 || vert == 2 ? 1 : 0, vert > 1 ? 1 : 0);
    float3 p = turn(q, float3(c.x * 2 - 1, 1 - c.y * 2, 0)) * where.w + where.xyz;
    float row = floor(prm.z / 16); o.uv = float4((c + float2(prm.z - row * 16, row)) / 16, 1, prm.x);
#else
    float4 pos, uv, nor, open;
    asm {
        vfetch pos, vert, position0;
        vfetch nor, vert, normal0;
        vfetch open, vert, binormal0;
        vfetch uv, vert, texcoord0;
    };
    float3 p = turn(q, pos.xyz) * where.w + where.xyz;
    // the open part of the sky is a cone: the vertex is in sunlight when the sun is inside it
    float edge = sqrt(saturate(1 - pos.w)); o.uv = float4(uv.xy, pos.w, prm.x * smoothstep(edge - .25, edge + .25, dot(turn(q, open.xyz), gSunVS.xyz)));
#endif
    o.h = clipPos(p); float3 g = glow(p, prm.w * prm.y);
#if PART
    float4 tan, wear; asm {
        vfetch tan, vert, tangent0;
        vfetch wear, vert, color0;
    };
    o.n = float4(turn(q, nor.xyz), g.x); o.t = float4(turn(q, tan.xyz), g.y); o.v = float4(-p, g.z); o.k = float4(wear.xy, prm.y, 0);
#else
    float3 x = turn(q, float3(1, 0, 0)), y = turn(q, float3(0, 1, 0)), z = turn(q, float3(0, 0, 1));
    o.row0 = float4(x.x, y.x, z.x, g.x); o.row1 = float4(x.y, y.y, z.y, g.y); o.row2 = float4(x.z, y.z, z.z, g.z); o.uv.zw *= prm.y;
#endif
    return o;
}

float3 fill(float3 n) { float4 n1 = float4(n, 1); return saturate(float3(dot(gSH[0], n1), dot(gSH[1], n1), dot(gSH[2], n1))); }

#if PART
float4 ps(VO i) : COLOR0 {
    float4 c = tex2D(gColor, i.uv.xy); float3 m; m.xy = tex2D(gNormal, i.uv.xy).xy * 2 - 1; m.z = sqrt(saturate(1 - dot(m.xy, m.xy)));
#if HULL
    float gloss = tex2D(gGloss, i.uv.xy).r; float3 albedo = lerp(c.rgb * (.68 - .62 * i.k.x), .17, i.k.y) * i.k.z; gloss = lerp(gloss * (1 - .6 * i.k.x), .62, i.k.y);
    const float3 mirror = 0;
#else
    float gloss = c.a; float3 albedo = c.rgb * c.rgb * ((1 - .85 * i.k.x) * i.k.z); float visor = saturate(gloss * 8 - 6.6); float3 mirror = float3(.62, .43, .17) * visor;     // gold film on the visor
#endif
    float3 Ng = normalize(i.n.xyz), T = normalize(i.t.xyz), N = normalize(T * m.x + cross(Ng, T) * m.y + Ng * m.z), V = normalize(i.v.xyz), H = normalize(V + gSun.xyz);
    float ndl = saturate(dot(N, gSun.xyz)), ndv = saturate(dot(N, V)), p = exp2(1 + 10 * gloss);
    float2 f = 1 - float2(saturate(dot(V, H)), ndv), f2 = f * f; f = f2 * f2 * f;
    float3 F0 = .045 + mirror, Fs = F0 + (1 - F0) * f.x, Fe = F0 + (1 - F0) * f.y;
    float3 key = gSunColor.rgb * (ndl * i.uv.w), env = texCUBElod(gEnv, float4(N * (2 * ndv) - V, 6 - 6 * gloss)).rgb;
    float3 g = gGlow.rgb * saturate(dot(N, float3(i.n.w, i.t.w, i.v.w)));
    return float4(albedo * (key + fill(N) * i.uv.z + g) + key * Fs * ((p + 2) * .125 * pow(saturate(dot(N, H)), p)) + env * env * Fe * (2 * gloss * i.uv.z), 1);
}
#else
float4 ps(VO i) : COLOR0 {
    float4 c = tex2D(gColor, i.uv.xy); float3 m; m.xy = tex2D(gNormal, i.uv.xy).xy * 2 - 1;
#if CARD
    clip(c.a - .45); m.z = sqrt(saturate(1 - dot(m.xy, m.xy)));
#else
    m.z = c.a * 2 - 1;
#endif
    float3 N = normalize(float3(dot(i.row0.xyz, m), dot(i.row1.xyz, m), dot(i.row2.xyz, m)));
    float3 light = gSunColor.rgb * (saturate(dot(N, gSun.xyz)) * i.uv.w) + fill(N) * i.uv.z + gGlow.rgb * saturate(dot(N, float3(i.row0.w, i.row1.w, i.row2.w)));
    return float4(c.rgb * c.rgb * light, 1);
}
#endif
