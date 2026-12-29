// build: vs ps_gas:KIND=0 ps_lava:KIND=1 ps_ocean:KIND=2 ps_rock:KIND=3 ps_flesh:KIND=4 ps_far:KIND=5
// Planet bodies. All lighting happens in the planet's own space, in planet radii: the unit sphere is exact per pixel, whatever the mesh is.
// The air comes from tables baked by tools/atmosphere.mjs; nothing is marched here.
float4 gClip[4]  : register(c0);    // rows; positions are camera relative
float4 gPlanet   : register(c4);    // centre - camera, radius
float4 gSpin     : register(c5);    // cos, sin
float4 gAxisA    : register(c6);    // detail projection: faces the side this world shows us, so it has no seam and no pole there
float4 gAxisB    : register(c7);    // w of A: tiles per radius
float4 gAxisV    : register(c8);

float4 gSunColor : register(c1);
float4 gEye      : register(c2);    // eye in planet space, w = |eye|^2 - 1
float4 gSun      : register(c3);    // sun in planet space, w pulse phase
float4 gAir      : register(c4);    // x scale height, y sqrt(pi H / 2), z unused, w brightness of the scattering table
float4 gExt      : register(c5);    // extinction per channel, w relief
float4 gEmitA    : register(c6);    // cool end of the glow, w strength
float4 gEmitB    : register(c7);    // hot end
float4 gCloud    : register(c8);    // colour, w amount
float4 gMisc     : register(c9);    // x cloud drift, y detail tone, z detail relief, w pulse
float4 gDetA     : register(c10);
float4 gDetB     : register(c11);
sampler2D gColour : register(s0);   // DXT1, PWL gamma
sampler2D gNormal : register(s1);   // DXN, x east, y south
sampler2D gMasks  : register(s2);   // DXT5: gloss, glow, cavity, cloud
sampler2D gScatRG : register(s3);   // DXN: square root of scattered red and green, range 2
sampler2D gScatBT : register(s4);   // DXN: same for blue, and view transmittance
sampler2D gSunT   : register(s5);   // DXT5A: sunlight left at the ground
sampler2D gDetN   : register(s6);   // DXN, tiles
sampler2D gDetT   : register(s7);   // DXT5A, tiles, mean .5
sampler2D gRing   : register(s8);   // DXT5 with mips

struct VO { float4 p : POSITION; float3 o : TEXCOORD0; float2 uv : TEXCOORD1; float4 d : TEXCOORD2; };
VO vs(float2 a : POSITION) {        // longitude and latitude in turns and half turns
    VO o; float2 s, c; sincos(float2(a.x * 6.2831853 - 3.14159265, a.y * 3.14159265), s, c);
    float3 v = float3(s.y * c.x, c.y, s.y * s.x);
    float4 w = float4(float3(gSpin.x * v.x - gSpin.y * v.z, v.y, gSpin.y * v.x + gSpin.x * v.z) * gPlanet.w + gPlanet.xyz, 1);
    o.p = float4(dot(gClip[0], w), dot(gClip[1], w), dot(gClip[2], w), dot(gClip[3], w)); o.o = v; o.uv = a;
    float2 q = float2(dot(v, gAxisA.xyz), dot(v, gAxisB.xyz)) * rsqrt(max(.5 + .5 * dot(v, gAxisV.xyz), .02)) * gAxisA.w;   // equal-area
    o.d = float4(q, float2(q.x * .8 - q.y * .6, q.x * .6 + q.y * .8) * 2.63 + .37); return o;
}

float curve(float m) { return .5 + .625 * m / (abs(m) + .25); }

#if KIND == 5
struct VI { float3 o : TEXCOORD0; float2 uv : TEXCOORD1; };                            // distant worlds have no detail
#else
struct VI { float3 o : TEXCOORD0; float2 uv : TEXCOORD1; float4 d : TEXCOORD2; };
#endif
float4 ps(VI i) : COLOR0 {
    float3 rd = normalize(i.o - gEye.xyz), L = gSun.xyz;
    float b = dot(gEye.xyz, rd), ndv = sqrt(max(b * b - gEye.w, 1e-5));
    float3 P = gEye.xyz - rd * (b + ndv); float mu = dot(P, L), g = dot(rd, L);
    float3 alb = tex2D(gColour, i.uv).rgb;
#if KIND == 5
    float4 mk = tex2D(gMasks, i.uv);
#else
    float2 det = tex2D(gDetN, i.d.xy).xy + tex2D(gDetN, i.d.zw).xy - 1, fray = det * float2(.0006, .0012);   // frays the masks by a texel or two: hides their blocks, gives glowing edges detail
    float4 mk = tex2D(gMasks, i.uv + fray);
#endif
    float st = tex2D(gSunT, float2(curve(mu) * .99609 + .00195, .5)).r;
    float3 sun = gSunColor.rgb * exp2(gExt.rgb * log2(st + 1e-4));
#if KIND == 5
    float cl = mk.a * gCloud.w, nl = saturate(mu);
    alb = lerp(alb, gCloud.rgb, cl); float em = mk.g * (1 - cl); float3 c;
#else
    float inv = rsqrt(max(dot(P.xz, P.xz), 1e-4)); float3 E = float3(-P.z, 0, P.x) * inv, S = cross(P, E);
    float2 slope = (tex2D(gNormal, i.uv).xy * 2 - 1) * gExt.w;
    float raw = tex2D(gDetT, i.d.xy).r + tex2D(gDetT, i.d.zw).r - 1, tone = raw; det *= gMisc.z;
#if KIND == 2
    det *= 1 - mk.r; tone *= 1 - mk.r;                                                 // water has no grain
#endif
    alb *= 1 + tone * gMisc.y;
    float3 N = normalize(P + E * slope.x + S * slope.y + gDetA.xyz * det.x + gDetB.xyz * det.y);
#if KIND == 3
    float nl = saturate(dot(N, L)) * saturate((mu + .10 - (1 - mk.b) * .55) * 9);       // hollows fill with shadow as the sun goes down
#else
    float nl = saturate(dot(N, L) * .96 + .04) * saturate((mu + .20 - (1 - mk.b) * .40) * 6);
#endif
#if KIND == 0
    float k = -P.y / L.y;                                                              // where the way to the sun crosses the ring plane
    float2 rq = P.xz + L.xz * k; float od = tex2D(gRing, float2(length(rq) * .97087 - 1.28155, .5)).a;
    if (k > 0) nl *= exp(-4.4 * od) * .92 + .08;
#endif
    float em = mk.g, cl = 0;
#if KIND != 3
    float2 toUV = float2(inv * .159155, .31831);
    float2 cuv = i.uv + fray + float2(gMisc.x, 0) - float2(dot(rd, E), dot(rd, S)) * toUV * (.010 / (ndv + .25));      // the deck floats above the ground
    cl = tex2D(gMasks, cuv).a; cl = saturate(cl + raw * cl * (1 - cl) * 1.6);
    float cs = tex2Dbias(gMasks, float4(cuv + float2(dot(L, E), dot(L, S)) * toUV * (.013 / (abs(mu) + .35)), 0, 1)).a;
    float lift = clamp(.78 + (cl - cs) * 1.3, .3, 1.5); cl *= gCloud.w; cs *= gCloud.w;
#if KIND == 1
    float deep = tex2D(gMasks, i.uv + fray + float2(dot(rd, E), dot(rd, S)) * toUV * (.006 / (ndv + .3))).g; em = saturate(max(em * .85, deep) * (1 + raw * .24));   // melt lies below the lip of the crack
#endif
    nl *= 1 - cs * .75 * (1 - cl);
    alb = lerp(alb, gCloud.rgb * lift, cl); nl = lerp(nl, saturate(mu * .96 + .04), cl * .8); em *= 1 - cl * .85;
#endif
    float3 c;
#endif
    c = alb * nl * sun;
#if KIND == 2 || KIND == 4
    { float3 H = normalize(L - rd), M = normalize(P * 2 + N); float nh = saturate(dot(M, H)), f = 1 - ndv; f *= f; f = .04 + .96 * f * f * (1 - ndv);
      c += sun * ((pow(nh, 160) * 1.7 + pow(nh, 18) * .10) * saturate(1 + raw * 1.1) * (.2 + f) * mk.r * (1 - cl)); }
#endif
#if KIND == 4
    { float q = (mu + .04) * 8; c += alb * float3(1, .10, .05) * gSunColor.rgb * (.24 * exp(-q * q)); }     // light bleeding through skin at the edge of night
#endif
#if KIND == 2
    em *= saturate(.5 - mu * 4);
#endif
    em *= em;
#if KIND == 1
    c += lerp(gEmitA.rgb, gEmitB.rgb, em) * (em * (.12 + .88 * em) * gEmitA.w * gMisc.w);   // the melt keeps its dark skin instead of washing out
#else
    c += lerp(gEmitA.rgb, gEmitB.rgb, em) * (em * gEmitA.w * gMisc.w);
#endif
#if KIND != 3
    float2 at = float2(ndv * .57053 / (ndv + .15) + .00195, curve(mu - g * gAir.x / (ndv + gAir.y)) * .99219 + .00391);
    float2 rg = tex2D(gScatRG, at).xy, bt = tex2D(gScatBT, at).xy; float3 sc = float3(rg, bt.x);
    c = c * (.25 + .75 * bt.y) + gSunColor.rgb * sc * sc * (gAir.w * (.42 + .30 * g * g));
#endif
    return float4(c, 1);
}
