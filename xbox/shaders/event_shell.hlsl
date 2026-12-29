// build: vs vs_strip:STRIP=1 ps_shadow ps_storm:STORM=1 ps_cities:CITIES=1 ps_answer:ANSWER=1 ps_tracks:TRACKS=1 ps_band:BAND=1
// Things that happen on a world's surface, drawn on a cap (or a strip) a hair above it and blended premultiplied.
float4 gClip[4] : register(c0);
float4 gBall    : register(c4);     // centre - camera, cap radius
float4 gAxis    : register(c5);     // cap centre, w angular size
float4 gT       : register(c6);     // cap right
float4 gB       : register(c7);     // cap up, w height of the cap relative to its width
float4 gPath[4] : register(c8);     // STRIP: e1 + path radius, e2 + head angle, e3 + half width, xyz sun + w length in radians
float4 gSun     : register(c0);     // pixel
float4 gSunColor: register(c1);
float4 gA       : register(c2);
float4 gC       : register(c3);
float4 gD       : register(c4);
float4 gE       : register(c5);
float4 gTw      : register(c6);
float4 gBw      : register(c7);
sampler2D gMap  : register(s0);
sampler2D gCode : register(s1);

struct VO { float4 h : POSITION; float4 n : TEXCOORD0; float3 v : TEXCOORD1; };
VO vs(float2 p : POSITION) {
    VO o; float3 n; float2 uv = p; float k = 1;
#if STRIP
    // from a point on the path, follow the light down to the surface
    float a = gPath[1].w - p.x * gPath[3].w, s, c; sincos(a, s, c);
    float taper = saturate(p.x * 9) * saturate((1 - p.x) * 5), y = p.y * gPath[2].w * taper;
    float3 q = (gPath[0].xyz * c + gPath[1].xyz * s) * gPath[0].w + gPath[2].xyz * y; float b = dot(q, gPath[3].xyz), disc = b * b - dot(q, q) + gBall.w * gBall.w;
    k = saturate(disc / (gBall.w * gBall.w) * 14) * (b > 0); n = normalize(q - gPath[3].xyz * (b - sqrt(max(disc, 0)))); uv = float2(p.x, p.y);
#else
    p.y *= gB.w; uv = p; float r = length(p), s, c; sincos(r * gAxis.w, s, c); n = gAxis.xyz * c + (gT.xyz * p.x + gB.xyz * p.y) * (r > 0 ? s / r : 0);
#endif
    float4 w = float4(gBall.xyz + n * gBall.w, 1); o.h = float4(dot(gClip[0], w), dot(gClip[1], w), dot(gClip[2], w), dot(gClip[3], w));
    o.n = float4(n, uv.x); o.v = float3(-dot(normalize(w.xyz), n), uv.y, k); return o;             // facing, v, strength
}

#if BAND
float4 ps(float3 v : TEXCOORD1) : COLOR0 { return float4(0, 0, 0, gA.x * v.z * (1 - smoothstep(.45, 1, abs(v.y)))); }
#else
float4 ps(float4 nn : TEXCOORD0, float3 v : TEXCOORD1) : COLOR0 {
    float2 p = float2(nn.w, v.y); float r2 = dot(p, p), face = saturate(v.x * 6);
#if STORM
    // gA: cos, sin of the slow layer, opening, time. gC: cos, sin of the fast layer. gD, gE: flash position + strength. Counter-rotates against the painted storm.
    float r = sqrt(r2); float2 a = float2(p.x * gA.x - p.y * gA.y, p.x * gA.y + p.y * gA.x), b = float2(p.x * gC.x - p.y * gC.y, p.x * gC.y + p.y * gC.x);
    float arm = tex2D(gMap, a * .5 + .5).x, arm2 = tex2D(gMap, b * .42 + .5).x, bill = tex2D(gMap, p * .8 + .5).y;
    float edge = r + (arm - .5) * .30, hole = 1 - smoothstep(.22, .60, edge), veil = 1 - smoothstep(.52, .98, edge);
    float lit = saturate(dot(nn.xyz, gSun.xyz)); float3 cloud = gSunColor.rgb * gTw.rgb * lit * (.25 + 1.1 * arm * arm2 + .35 * arm);
    float alpha = gA.z * saturate(veil * (.55 + .45 * arm2) + hole);
    float2 d0 = p - gD.xy, d1 = p - gE.xy; float f = gD.z * exp(-dot(d0, d0) * gD.w) + gE.z * exp(-dot(d1, d1) * gE.w);
    float3 glow = gBw.rgb * f * (.30 + .85 * bill) * (.45 + .8 * arm2) * (1 - smoothstep(.35, .85, r));
    return float4(cloud * alpha * (1 - .955 * hole) + glow * gA.z, alpha) * face;
#elif CITIES || ANSWER
    float2 m = tex2D(gMap, float2(p.x, -p.y) * .5 + .5).xy; float night = smoothstep(.03, -.10, dot(nn.xyz, gSun.xyz)) * face * saturate((1 - r2) * 6);
#if CITIES
    // gA: x orders below this are dark, y strength of the blackout over the world's own lights, z 1 hides the square, w flicker
    float on = saturate((m.y - gA.x) * 60 + 1) , sq = step(.75, m.y); on *= 1 - gA.w * saturate(1 - abs(m.y - gA.x) * 8);
    return float4(gC.rgb * m.x * m.x * night * on * (1 - gA.z * sq), night * gA.y * (1 - on));
#else
    // gA: x orders below this answer, y clock in periods, z delay across the night side, w 1 = all burn steadily
    float say = max(tex2D(gCode, float2(gA.y - m.y * gA.z, .5)).x, gA.w), on = saturate((gA.x - m.y) * 40);
    return float4(gC.rgb * m.x * m.x * night * on * say, 0);
#endif
#elif TRACKS
    // gA: spacing, first and last number, crater size. gTw, gBw: the cap's axes. Each one only changes how the ground there is lit.
    float x = p.x * gA.x, id = floor(x); float2 q = float2(frac(x) - .5, p.y * gA.x + .10 * sin(id * 2.4)) * gA.w; float in_ = step(gA.y, id) * step(id, gA.z) * step(max(abs(q.x), abs(q.y)), .5);
    float2 m = tex2Dgrad(gMap, float2(q.x, -q.y) + .5, ddx(p) * gA.x * gA.w, ddy(p) * gA.x * gA.w).xy * 2 - 1; float fresh = .55 + .45 * saturate((id - gA.y) / 24);
    m *= fresh * in_; float3 N = normalize(nn.xyz + gTw.xyz * m.x - gBw.xyz * m.y); float was = saturate(dot(nn.xyz, gSun.xyz)), d = saturate(dot(N, gSun.xyz)) - was;
    return float4(gC.rgb * gSunColor.rgb * max(d, 0) * .8, saturate(-d / (was + .02))) * face;
#else
    return float4(0, 0, 0, gA.x * (1 - smoothstep(.70, .92, sqrt(r2))) * face);                      // a moon's shadow. There is no moon
#endif
}
#endif
