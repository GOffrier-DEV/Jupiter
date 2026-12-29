// build: vs vs_shadow:SHADOW=1 vs_jet:JET=1 ps ps_lit:LIT=1 ps_lit_shadow:LIT=1,SHADOW=1 ps_burnt:BURNT=1 ps_burnt_shadow:BURNT=1,SHADOW=1
// Uber surface shader for hulls. Static permutations by define: LIT (windows), BURNT (torn halves), SHADOW (samples the hero's shadow map), JET (instanced fighters).
// Key light: Lambert + normalised Blinn-Phong, metal where the paint is worn. Fill: planetshine + prefiltered cubemap + rim.
float4 gClip[4]  : register(c0);
float4 gWorld[3] : register(c4);    // object to camera-relative world, scale included
float4 gPlanet   : register(c7);    // centre - camera, radius
float4 gSunVS    : register(c8);    // w normal offset for shadows, world units
float4 gLight[3] : register(c9);    // camera-relative position to shadow map u, v, depth
float4 gSeed     : register(c12);   // xy where this hull sits in the mask
float4 gJet[27]  : register(c16);
float4 gSun      : register(c0);    // pixel constants
float4 gSunColor : register(c1);
float4 gWindow   : register(c2);    // w power, 1 = all decks, falling to 0 from the bow
float4 gShineDir : register(c3);    // planetshine direction, w rim strength
float4 gShine    : register(c4);    // planetshine colour, w flicker of failing decks
float4 gAmbient  : register(c5);    // light with no direction: haze, stars, the far side of the planet
float4 gEnvScale : register(c6);    // w slow time for embers
sampler2D gAlbedo : register(s0);   // DXT1, PWL gamma, cavity multiplied in
sampler2D gNormal : register(s1);   // DXN
sampler2D gGloss  : register(s2);   // DXT5A, normal variance folded into its mips
sampler2D gEmit   : register(s3);   // DXT5A
samplerCUBE gEnv  : register(s4);   // sqrt encoded, one gloss step per mip
sampler2D gDetail : register(s5);   // DXN, small plating, tiles
sampler2D gMask   : register(s6);   // r panel tone, g wear breakup, b soot, a deck power
sampler2D gShadow : register(s7);   // D24S8, point sampled

struct VI { float4 p : POSITION; float3 n : NORMAL; float3 t : TANGENT; float2 uv : TEXCOORD0;
#if JET
    float2 id : TEXCOORD1;
#endif
};
struct VO { float4 h : POSITION; float4 v : TEXCOORD0; float4 n : TEXCOORD1; float4 t : TEXCOORD2; float4 uv : TEXCOORD3;
#if SHADOW
    float3 lp : TEXCOORD4;
#endif
};

VO vs(VI i) {
    VO o; float4 p = float4(i.p.xyz * 1.4, 1);
#if JET
    float4 W0 = gJet[i.id.x], W1 = gJet[i.id.x + 1], W2 = gJet[i.id.x + 2];
#else
    float4 W0 = gWorld[0], W1 = gWorld[1], W2 = gWorld[2];
#endif
    float3 w = float3(dot(W0, p), dot(W1, p), dot(W2, p)); float4 w1 = float4(w, 1);
    o.h = float4(dot(gClip[0], w1), dot(gClip[1], w1), dot(gClip[2], w1), dot(gClip[3], w1));
    float3 n = float3(dot(W0.xyz, i.n), dot(W1.xyz, i.n), dot(W2.xyz, i.n));
    o.n = float4(n, i.p.w);
    // analytic eclipse: how far this point's line to the sun passes from the planet's centre
    float3 c = gPlanet.xyz - w; float b = dot(c, gSunVS.xyz);
    float e = b > 0 ? smoothstep(.97, 1.03, length(c - gSunVS.xyz * b) / gPlanet.w) : 1;
#if SHADOW
    float open = saturate(i.p.w * 4);
#else
    float open = saturate(i.p.w * 2.6 - .75);     // no shadow map on these: baked occlusion keeps the sun out of the trenches
#endif
    o.t = float4(dot(W0.xyz, i.t), dot(W1.xyz, i.t), dot(W2.xyz, i.t), e * open);
    o.v = float4(-w, p.z); o.uv = float4(i.uv, p.z * .5 + gSeed.x, p.y + p.x * .6 + gSeed.y);
#if SHADOW
    float4 s = float4(w + normalize(n) * gSunVS.w, 1); o.lp = float3(dot(gLight[0], s), dot(gLight[1], s), dot(gLight[2], s));
#endif
    return o;
}

float shadow(float3 p) {            // 2x2 percentage-closer with bilinear weights, as in the SDK's ShadowMap sample
    float4 d, k; float2 uv = p.xy;
    asm {
        tfetch2D d.x___, uv, gShadow, OffsetX = -0.5, OffsetY = -0.5, MagFilter=point, MinFilter=point, MipFilter=point, AnisoFilter=disabled, UseComputedLOD=false
        tfetch2D d._x__, uv, gShadow, OffsetX =  0.5, OffsetY = -0.5, MagFilter=point, MinFilter=point, MipFilter=point, AnisoFilter=disabled, UseComputedLOD=false
        tfetch2D d.__x_, uv, gShadow, OffsetX = -0.5, OffsetY =  0.5, MagFilter=point, MinFilter=point, MipFilter=point, AnisoFilter=disabled, UseComputedLOD=false
        tfetch2D d.___x, uv, gShadow, OffsetX =  0.5, OffsetY =  0.5, MagFilter=point, MinFilter=point, MipFilter=point, AnisoFilter=disabled, UseComputedLOD=false
        getWeights2D k, uv, gShadow, MagFilter=linear, MinFilter=linear, UseComputedLOD=false
    };
    k = float4((1 - k.x) * (1 - k.y), k.x * (1 - k.y), (1 - k.x) * k.y, k.x * k.y);
    return dot(step(p.zzzz, d), k);
}

float4 ps(float4 vv : TEXCOORD0, float4 nn : TEXCOORD1, float4 tt : TEXCOORD2, float4 uv : TEXCOORD3
#if SHADOW
    , float3 lp : TEXCOORD4
#endif
    ) : COLOR0 {
    float3 albedo = tex2D(gAlbedo, uv.xy).rgb; float gloss = tex2D(gGloss, uv.xy).r; float4 mask = tex2D(gMask, uv.zw);
    float3 m; m.xy = tex2D(gNormal, uv.xy).xy * 2 - 1 + (tex2D(gDetail, uv.xy * 7).xy * 2 - 1) * .7; m.z = sqrt(saturate(1 - dot(m.xy, m.xy)));
    float3 Ng = normalize(nn.xyz), T = normalize(tt.xyz);
    float3 N = normalize(T * m.x + cross(Ng, T) * m.y + Ng * m.z), V = normalize(vv.xyz), H = normalize(V + gSun.xyz);
    // paint: every panel its own tone and polish, soot over it, bare metal where edges stand proud
    float ao = nn.w, soot = saturate(mask.b * 2.4 - 1.25), wear = saturate(ao * 14 - 12.7) * mask.g;
    albedo = albedo * ((.62 + .72 * mask.r) * (1 - .62 * soot)) + wear * .10;
    gloss = saturate(gloss + (mask.r - .5) * .34 + wear * .16 - soot * .22);
#if BURNT
    float dist = abs(vv.w - .02), char_ = smoothstep(.02, .36, dist + (mask.b - .5) * .30);
    albedo *= .10 + .90 * char_; gloss *= .45 + .55 * char_;
#endif
    float ndl = saturate(dot(N, gSun.xyz)), ndv = saturate(dot(N, V)), f0 = .07 + .33 * saturate(gloss * 3 - 1.15);
    float p = exp2(1 + 10 * gloss);
    float2 f = 1 - float2(saturate(dot(V, H)), ndv); float2 f4 = f * f; f4 *= f4; f = f0 + (1 - f0) * f4 * f;
    float spec = (p + 2) * .125 * pow(saturate(dot(N, H)), p) * f.x;
    float3 key = gSunColor.rgb * (ndl * tt.w * saturate(dot(Ng, gSun.xyz) * 8 + .6));      // bumps on a plate that faces away stay dark
#if SHADOW
    key *= shadow(lp);
#endif
    float up = dot(N, gShineDir.xyz);
    float3 fill = (gShine.rgb * saturate(up) + gAmbient.rgb * (.35 + 1.9 * mask.r * mask.r)) * ao, rim = gShine.rgb * (gShineDir.w * f4.y * saturate(up * .6 + .5) * ao);
    float3 env = texCUBElod(gEnv, float4(N * (2 * ndv) - V, 6 - 6 * gloss)).rgb;
    float3 c = albedo * (key + fill) + key * spec + rim + env * env * gEnvScale.rgb * (f.y * gloss * ao);
#if LIT
    // whole stretches of deck are dark, a few are failing, and a dying ship loses them from the bow
    float deck = saturate(mask.a * 12 - 4.6) * saturate((gWindow.w * 2 - 1 - vv.w) * 30) * (1 - gShine.w * saturate(mask.a * 30 - 27.6));
    c += gWindow.rgb * (tex2D(gEmit, uv.xy).r * deck);
#endif
#if BURNT
    // embers: only deep inside the wound and along its lip
    float2 e = tex2D(gMask, uv.zw * float2(11, 7) + gEnvScale.w).gb; float hot = e.x * e.y * saturate(1.1 - dist * 9) * saturate(1.4 - ao * 2);
    c += float3(1.25, .20, .030) * (hot * hot * 3);
#endif
    return float4(c, 1);
}
