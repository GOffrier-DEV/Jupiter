// build: vs ps
// Milky Way cubemap plus the wide glow round the sun. One RECTLIST at clip z = 0, after the opaques, so early Z removes every covered pixel.
float3 gRay[3]   : register(c4);    // vertex: view direction at the screen centre, half width, half height
float4 gHalf     : register(c7);    // half the screen size in pixels
float3 gSun      : register(c8);
float3 gScale    : register(c2);    // pixel: cubemap range
float3 gHaze     : register(c3);    // sun glow colour, already dimmed when a planet hides the sun
samplerCUBE gSky : register(s0);    // DXT5: rgb = colour / max channel, a = sqrt(max channel / range)
struct VO { float4 p : POSITION; float4 d : TEXCOORD0; float grain : TEXCOORD1; };             // d.w = towards the sun; everything linear is done per vertex
VO vs(int i : INDEX) {
    float2 q = float2(i == 1 ? 1 : -1, i == 2 ? -1 : 1);
    VO o; o.p = float4(q, 0, 1); float3 d = gRay[0] + gRay[1] * q.x + gRay[2] * q.y; o.d = float4(d, dot(d, gSun));
    o.grain = dot(q * gHalf.xy, float2(.06711056, .00583715)); return o;
}
float4 ps(float4 d : TEXCOORD0, float grain : TEXCOORD1) : COLOR0 {
    float4 t = texCUBE(gSky, d.xyz);
    float2 g = d.w * rsqrt(dot(d.xyz, d.xyz)) * float2(11.5, 92) - float2(11.5, 92);     // exp(-8 (1 - cos)) and exp(-64 (1 - cos)): wide and close glow
    float3 c = t.rgb * (t.a * t.a) * gScale + gHaze * (exp2(g.x) * .018 + exp2(g.y) * .10);
    float n = frac(52.9829189 * frac(grain)) - .5;     // interleaved gradient noise, about one step of the 7e3 target
    return float4(c * (n * .03 + 1), 1);
}
