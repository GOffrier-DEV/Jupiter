// build: vs ps ps_jump:JUMP=1 ps_streak:BLUR=6,CUT=1 ps_air:AIR=1 ps_smear:SMEAR=1 ps_meter:METER=1 ps_iris:IRIS=1 ps_down:DOWN=1 ps_blur:BLUR=2 ps_wide:BLUR=6 ps_mix:MIX=1 ps_size:SIZE=1
// The whole post chain. Every pass is one RECTLIST primitive without a vertex buffer, drawn with D3DRS_HALFPIXELOFFSET on, so uv lands on pixel centres.
//   down  1280x720 -> 320x180, mostly what is brighter than 1; blur / wide  one direction of a Gaussian (5 or 13 fetches); mix  adds the three scales;
//   meter, iris  log brightness on a 32x32 grid, then its slow average: the camera's exposure, never read by the CPU
//   air   sunlit dust with the planet's shadow in it, 160x90;  streak  one step of the horizontal lens streak, 160x90;  smear  jump motion blur, 640x360
//   ps    the final picture (ps_jump mixes the smear in): scene * bloom.a + bloom.rgb -> colour table -> grain and dither.
struct VO { float4 p : POSITION; float2 uv : TEXCOORD0; };
VO vs(int i : INDEX) {
    float2 q = float2(i == 1 ? 1 : 0, i == 2 ? 1 : 0);
    VO o; o.p = float4(q.x * 2 - 1, 1 - q.y * 2, 0, 1); o.uv = q; return o;
}
sampler2D g0 : register(s0);
sampler2D g1 : register(s1);
sampler2D g2 : register(s2);
sampler3D gGrade : register(s2);
sampler2D gGrain : register(s3);
float4 k[8] : register(c0);
#define NEAR .01                                 // kNear in main.cpp; depth = near / distance along the view, 0 = nothing there

#if SIZE
float4 ps(float2 uv : TEXCOORD0) : COLOR0 { return tex2D(g0, uv); }     // the finished 1280x720 picture to the size of the screen
#elif DOWN
// Nine 2x2 averages, tent weighted: every scene pixel counts the same wherever it falls in the 4x4 cell, so a drifting star keeps its bloom.
// The knee is smooth because a hard threshold is what makes small lights flicker; the brightness weight only holds back the very brightest.
// tested: a 1 px light drifting across cells varies +-18% here, +-29% with four plain taps and a threshold.
float4 ps(float2 uv : TEXCOORD0) : COLOR0 {     // k0.xy = 2 scene pixels
    float3 sum = 0; float w = 0;
    [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) {
        float3 c = tex2D(g0, uv + float2(x, y) * k[0].xy).rgb;
        float l = max(c.r, max(c.g, c.b)), t = (x ? 1 : 2) * (y ? 1 : 2), a = t / (1 + .05 * l);
        sum += c * (l * l / (l * l + 2.4) * a); w += a;
    }
    return float4(sum / w, 1);
}
#elif METER
float4 ps(float2 uv : TEXCOORD0) : COLOR0 {     // four filtered reads per cell
    float s = 0; [unroll] for (int i = 0; i < 4; i++) s += log2(max(dot(tex2D(g0, uv + float2(i % 2 - .5, i / 2 - .5) / 64).rgb, float3(.2126, .7152, .0722)), .002));
    return s * .25 + 10;                         // kept positive
}
#elif IRIS
float4 ps() : COLOR0 {                           // k0.x = how much of the new value to take; r = slow average, g = this frame
    float s = 0; [unroll] for (int i = 0; i < 16; i++) s += tex2D(g0, float2(i % 4 + .5, i / 4 + .5) / 4).r;
    s = exp2(s / 16 - 10); return float4(lerp(tex2D(g1, .5).r, s, k[0].x), s, 0, 1);
}
#elif AIR
sampler3D gDust : register(s1);
float4 ps(float2 uv : TEXCOORD0) : COLOR0 {     // k0-k2 = view right, up, forward scaled to the lens; k3 = (camera - planet) / R, near / R; k4 = sun colour * gain, drift; k5 = bounce * gain; k6 = sun
    float3 ray = k[2].xyz + k[0].xyz * (uv.x * 2 - 1) + k[1].xyz * (1 - uv.y * 2); float l = length(ray);
    float m = min(k[3].w / max(tex2D(g0, uv).x, 1e-4) * l, 5.5) / 8, j = tex2D(gGrain, uv * float2(2.5, 1.40625)).r; ray /= l;
    float lit = 0, all = 0;
    [unroll] for (int i = 0; i < 8; i++) {
        float3 p = k[3].xyz + ray * (m * (i + j)); float g = dot(p, k[6].xyz);
        float d = tex3D(gDust, p * .175 + k[4].w).r; all += d;
        lit += d * (g < 0 ? smoothstep(.94, 1.06, length(p - k[6].xyz * g)) : 1);
    }
    float c = saturate(dot(ray, k[6].xyz)); c *= c;
    return float4((k[4].rgb * (lit * (.35 + 1.3 * c * c)) + k[5].rgb * all) * m, 1);
}
#elif SMEAR
#define TAPS 6.0                                 // sky.h stretches the stars to fill the gaps between these
float4 ps(float2 uv : TEXCOORD0) : COLOR0 {     // k0-k2 as above; k3 = camera now - camera before, shutter; k4-k6 = the old right, up, forward, divided by its lens; a = how much blur there is
    float3 ray = k[2].xyz + k[0].xyz * (uv.x * 2 - 1) + k[1].xyz * (1 - uv.y * 2);
    float3 w = ray * min(NEAR / max(tex2D(g1, uv).x, 1e-5), 11) + k[3].xyz;     // the sky is pulled close so that it streaks past
    float z = max(dot(w, k[6].xyz), .01); float2 v = uv - float2(dot(w, k[4].xyz), -dot(w, k[5].xyz)) / z * .5 - .5;
    v *= k[3].w; float n = length(v); v *= min(1, .24 / max(n, 1e-5));
    float j = tex2D(gGrain, uv * float2(10, 5.625)).r * .6 - .3; float3 c = 0;
    [unroll] for (int i = 0; i < TAPS; i++) c += tex2D(g0, uv + v * ((i + .5 + j) / TAPS - .5)).rgb;
    return float4(c / (TAPS * 32), saturate(n * 400 - .6));
}
#elif BLUR
float4 ps(float2 uv : TEXCOORD0) : COLOR0 {     // k0.z = centre weight, k1.. = offset.xy, weight
    float3 c = tex2D(g0, uv).rgb * k[0].z;
    for (int i = 1; i <= BLUR; i++) c += (tex2D(g0, uv + k[i].xy).rgb + tex2D(g0, uv - k[i].xy).rgb) * k[i].z;
#if CUT                                         // only lamps and flashes streak, not a bright planet
    float l = max(c.r, max(c.g, c.b)); c *= saturate(l - k[7].x) / max(l, .001);
#endif
    return float4(c, 1);
}
#elif MIX
// Exposure and vignette ride in alpha, so the full-screen pass gets them from the fetch it makes anyway.
sampler2D gIris : register(s3);
sampler2D gAir : register(s4);
sampler2D gStreak : register(s5);
float4 ps(float2 uv : TEXCOORD0) : COLOR0 {     // k0-k2 = colour of each scale, k0.w = exposure, k1.w = 0 to 1: fades in after a film, k3 = streak colour, k3.w = 1: meter the scene
    float2 d = (uv - .5) * float2(1.1111, 1), m = tex2D(gIris, .5).rg;
    // the slow iris, and a limiter that catches sudden flashes and blackouts
    float r = m.y / max(m.x, .004), a = clamp(.075 / max(m.x, .004), .5, 1.35) * (r > 1.25 ? pow(1.25 / r, .85) : r < .7 ? min(sqrt(.7 / max(r, .001)), 1.5) : 1);
    float e = lerp(k[0].w, 1.05 * a, k[3].w) * (1 - .35 * smoothstep(.08, .62, dot(d, d) * 1.6)) * k[1].w;
    return float4((tex2D(g0, uv).rgb * k[0].rgb + tex2D(g1, uv).rgb * k[1].rgb + tex2D(g2, uv).rgb * k[2].rgb + tex2D(gAir, uv).rgb + tex2D(gStreak, uv).rgb * k[3].rgb) * e, e);
}
#else
sampler2D gSmear : register(s4);
#define N 32.0                                  // these three match tools/grade.mjs
#define K 1000.0
#define RANGE 14.96583                          // log2(1 + K * 32)
float4 ps(float2 uv : TEXCOORD0) : COLOR0 {     // k0.xy = grain offset, k0.zw = screen size / grain size
    float4 b = tex2D(g1, uv);
#if JUMP
    float4 h = tex2D(gSmear, uv); float3 c = lerp(tex2D(g0, uv).rgb, h.rgb * 32, h.a) * b.a + b.rgb;
#else
    float3 c = tex2D(g0, uv).rgb * b.a + b.rgb;
#endif
    float4 o = tex3D(gGrade, log2(1 + K * c) * ((N - 1) / N / RANGE) + .5 / N), g = tex2D(gGrain, uv * k[0].zw + k[0].xy) - .5;
    return float4(o.rgb + g.rgb * (o.a * .5) + g.a * (1 / 1023.0), 1);     // table alpha = strength * 8, grain unit = 4
}
#endif
