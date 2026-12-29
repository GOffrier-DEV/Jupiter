// build: vs vs_path:PATH=1 vs_under:PATH=1,UNDER=1 ps ps_long:LONG=1 ps_suit:SUIT=1 ps_under:UNDER=1
// Sculpted things: key light with the planet's eclipse, planetshine, lamps. PATH bends the mesh along a circle round the planet.
float4 gClip[4]  : register(c0);
float4 gWorld[3] : register(c4);    // object to camera-relative, scale included. PATH: centre + circle radius, head direction e1, e2 (direction of travel)
float4 gPlanet   : register(c7);    // centre - camera, radius
float4 gSunVS    : register(c8);    // w: lamps whose order is below this are out
float4 gSide     : register(c9);    // PATH: xyz e3, w head angle
float4 gBend     : register(c10);   // PATH: x mesh scale, y 1 / circle radius, z sway, w sway phase
float4 gCapT     : register(c11);   // UNDER: storm axes, divided by the storm's size
float4 gCapB     : register(c12);
float4 gSun      : register(c0);    // pixel
float4 gSunColor : register(c1);
float4 gLamp     : register(c2);    // emission colour
float4 gTint     : register(c3);    // albedo multiplier, w specular
float4 gSH[3]    : register(c4);
float4 gPoint    : register(c7);    // SUIT: lamp position - camera, w 1 / reach^2. UNDER: rotation cos, sin, opening, darkness
float4 gFlash    : register(c8);    // UNDER: flash position in the storm, strength
sampler2D gAlbedo : register(s0);
sampler2D gNormal : register(s1);

struct VI { float4 p : POSITION; float3 n : NORMAL; float3 t : TANGENT; float2 uv : TEXCOORD0; float4 c : COLOR0; };
struct VO { float4 h : POSITION; float4 v : TEXCOORD0; float4 n : TEXCOORD1; float4 t : TEXCOORD2; float4 uv : TEXCOORD3; };

VO vs(VI i, uniform float4 gScale : register(c13)) {
    VO o; float3 p = i.p.xyz * gScale.x, w, n, t;
#if PATH
    float a = gSide.w - p.x * gBend.x * gBend.y, s, c; sincos(a, s, c);
    float3 d = gWorld[1].xyz * c + gWorld[2].xyz * s, f = gWorld[2].xyz * c - gWorld[1].xyz * s;
    w = gWorld[0].xyz + d * (gWorld[0].w + p.y * gBend.x) + gSide.xyz * (p.z * gBend.x + gBend.z * i.c.g * sin(p.x * .20 - gBend.w));
    n = d * i.n.y + gSide.xyz * i.n.z - f * i.n.x; t = d * i.t.y + gSide.xyz * i.t.z - f * i.t.x;
#if UNDER
    w = gPlanet.xyz + normalize(w - gPlanet.xyz) * gPlanet.w * 1.0045;                   // laid onto the cloud deck: it is seen through the clouds, never above them
#endif
#else
    float4 q = float4(p, 1); w = float3(dot(gWorld[0], q), dot(gWorld[1], q), dot(gWorld[2], q));
    n = float3(dot(gWorld[0].xyz, i.n), dot(gWorld[1].xyz, i.n), dot(gWorld[2].xyz, i.n)); t = float3(dot(gWorld[0].xyz, i.t), dot(gWorld[1].xyz, i.t), dot(gWorld[2].xyz, i.t));
#endif
    float4 w1 = float4(w, 1); o.h = float4(dot(gClip[0], w1), dot(gClip[1], w1), dot(gClip[2], w1), dot(gClip[3], w1));
    float3 r = gPlanet.xyz - w; float b = dot(r, gSunVS.xyz), e = b > 0 ? smoothstep(.985, 1.03, length(r - gSunVS.xyz * b) / gPlanet.w) : 1;
    o.v = float4(-w, i.c.a * saturate((i.c.b - gSunVS.w) * 40 + 1)); o.n = float4(n, i.p.w); o.t = float4(t, e * saturate(i.p.w * 4));
#if UNDER
    o.uv = float4(dot(w - gPlanet.xyz, gCapT.xyz) + gCapT.w, dot(w - gPlanet.xyz, gCapB.xyz) + gCapB.w, i.c.r, i.c.g);
#else
    o.uv = float4(i.uv, i.c.r, i.c.g);
#endif
    return o;
}

#if UNDER
float4 ps(float4 vv : TEXCOORD0, float4 nn : TEXCOORD1, float4 uv : TEXCOORD3) : COLOR0 {
    // a body in the storm: hides the light behind it wherever the cloud is thin, and takes a little of the flash on its flank
    float2 q = uv.xy, m = float2(q.x * gPoint.x - q.y * gPoint.y, q.x * gPoint.y + q.y * gPoint.x);
    float cover = tex2D(gAlbedo, m * .42 + .5).x, bill = tex2D(gAlbedo, q * .8 + .5).y, r = length(q);
    float a = gPoint.z * (1 - smoothstep(.31, .56, r + cover * .12)) * saturate(1.15 - .52 * cover - .22 * bill), fl = gFlash.z * exp(-4 * dot(q - gFlash.xy, q - gFlash.xy));
    float3 n = normalize(nn.xyz); float edge = 1 - saturate(dot(n, normalize(vv.xyz)));
    return float4(gLamp.rgb * (a * fl * edge * edge * nn.w * .30), a * .93);
}
#else
float4 ps(float4 vv : TEXCOORD0, float4 nn : TEXCOORD1, float4 tt : TEXCOORD2, float4 uv : TEXCOORD3) : COLOR0 {
    float3 m, albedo; float spec = gTint.w;
#if LONG
    float2 h = float2(uv.x * 2, frac(uv.y * 2) * .49 + .005), dx = ddx(uv.xy) * float2(2, .98), dy = ddy(uv.xy) * float2(2, .98); m.xy = lerp(tex2Dgrad(gNormal, h, dx, dy).xy, tex2Dgrad(gNormal, h + float2(0, .5), dx, dy).xy, uv.w) * 2 - 1;
    albedo = lerp(tex2Dgrad(gAlbedo, h, dx, dy).rgb, tex2Dgrad(gAlbedo, h + float2(0, .5), dx, dy).rgb, uv.w);
#elif SUIT
    m.xy = (tex2D(gNormal, uv.xy).xy * 2 - 1) * (1 - uv.w); albedo = lerp(float3(.62, .60, .56), float3(.10, .07, .03), uv.w); spec += uv.w * .30;
#else
    m.xy = tex2D(gNormal, uv.xy).xy * 2 - 1; albedo = tex2D(gAlbedo, uv.xy).rgb;
#endif
    m.z = sqrt(saturate(1 - dot(m.xy, m.xy))); albedo *= gTint.rgb * uv.z;
    float3 Ng = normalize(nn.xyz), T = normalize(tt.xyz), N = normalize(T * m.x + cross(Ng, T) * m.y + Ng * m.z), V = normalize(vv.xyz);
    float hl = saturate(dot(N, normalize(V + gSun.xyz))); hl *= hl; hl *= hl; hl *= hl; hl *= hl;
    float4 n1 = float4(N, 1); float3 fill = saturate(float3(dot(gSH[0], n1), dot(gSH[1], n1), dot(gSH[2], n1)));
    float3 c = gSunColor.rgb * (saturate(dot(N, gSun.xyz)) * tt.w) * (albedo + spec * hl) + albedo * fill * nn.w;
#if SUIT
    float3 L = gPoint.xyz + vv.xyz; float d2 = dot(L, L); c += gLamp.rgb * (albedo + .05) * (saturate(dot(N, L) * rsqrt(d2) + .15) / (1 + d2 * gPoint.w) * .30 * nn.w);
#endif
    return float4(c + gLamp.rgb * vv.w, 1);
}
#endif
