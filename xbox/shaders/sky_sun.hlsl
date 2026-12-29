// build: vs ps
// The sun: a small saturated disc and a tight glare, in a quad round its direction. Depth hides the disc; the CPU dims the glare when a planet covers it.
float4 gClip[4] : register(c0);
float4 gAxis[3] : register(c4);     // direction to the sun, then two tangents scaled to the quad's half size
float3 gColor   : register(c2);     // pixel: glare colour * visibility
struct VO { float4 p : POSITION; float2 q : TEXCOORD0; };
VO vs(int i : INDEX) {
    float2 q = float2(i == 1 || i == 2 ? 1 : -1, i >= 2 ? 1 : -1); float3 d = gAxis[0].xyz + gAxis[1].xyz * q.x + gAxis[2].xyz * q.y;
    VO o; o.p = float4(dot(gClip[0].xyz, d), dot(gClip[1].xyz, d), 0, dot(gClip[3].xyz, d)); o.q = q; return o;
}
float4 ps(float2 q : TEXCOORD0) : COLOR0 {
    float r2 = dot(q, q), e = saturate(1 - r2);
    float glare = .0125 / (r2 + .0014) * .8 + exp2(-r2 * 26) * .22;                      // falls with the square of the angle, as in an eye or a clean lens
    float disc = saturate((.0068 - r2) * 420);                                          // 0.6 degrees in radius, softened over a pixel or two
    return float4(gColor * (glare * e * e) + disc * 30, 0);
}
