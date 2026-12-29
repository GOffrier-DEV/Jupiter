// build: vs ps
// The air above the edge of a world: a thin annulus facing the eye, one table lookup per pixel. Works in planet space like planet.hlsl.
float4 gClip[4]  : register(c0);
float4 gPlanet   : register(c4);    // centre - camera, radius
float4 gX        : register(c5);    // annulus axes, w: distance to the centre in radii
float4 gY        : register(c6);
float4 gZ        : register(c7);    // from the eye to the centre
float4 gRim      : register(c8);    // inner and outer radius
float4 gSun      : register(c0);
float4 gSunColor : register(c1);
float4 gEye      : register(c2);    // eye - centre in radii, world axes, w = |eye|^2
float4 gAir      : register(c3);    // x 1 / (top of the air), w brightness
sampler2D gScatRG : register(s0);
sampler2D gScatBT : register(s1);
struct VO { float4 p : POSITION; float3 o : TEXCOORD0; };
VO vs(float3 a : POSITION) {        // cos, sin, side
    float q = lerp(gRim.x, gRim.y, a.z), s = q / gX.w; float3 o = (gX.xyz * a.x + gY.xyz * a.y) * (q * sqrt(1 - s * s)) - gZ.xyz * (q * s);   // tangent point
    VO r; float4 w = float4(o * gPlanet.w + gPlanet.xyz, 1);
    r.p = float4(dot(gClip[0], w), dot(gClip[1], w), dot(gClip[2], w), dot(gClip[3], w)); r.o = o; return r;
}
float4 ps(float3 o : TEXCOORD0) : COLOR0 {
    float3 rd = normalize(o - gEye.xyz); float b = dot(gEye.xyz, rd); float3 T = gEye.xyz - rd * b;
    float dm = length(T), m = dot(T, gSun.xyz) / dm, g = dot(rd, gSun.xyz), h = saturate((dm - 1) * gAir.x), f = saturate(g);
    float2 at = float2(h * .49609 + .50195, (.5 + .625 * m / (abs(m) + .25)) * .99219 + .00391);
    float2 rg = tex2D(gScatRG, at).xy, bt = tex2D(gScatBT, at).xy; float3 sc = float3(rg, bt.x); f *= f; f *= f; f *= f;
    return float4(gSunColor.rgb * sc * sc * (gAir.w * (.42 + .30 * g * g + .9 * f)), 1 - bt.y);
}
