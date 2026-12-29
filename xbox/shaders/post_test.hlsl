// build: ps
// TEST_POST only: replaces the scene with known content. Left half: ramps and patches with exact values; right half: a bright planet edge, points and thin lines.
float4 k[1] : register(c0);                     // k0.x = time
float4 ps(float2 uv : TEXCOORD0) : COLOR0 {
    float2 p = floor(uv * float2(1280, 720)); float3 c = 0;
    if (p.x < 640) {
        float x = p.x / 639;
        if (p.y < 80) c = .0004 * exp2(x * 15.3);                                         // log ramp, neutral
        else if (p.y < 160) c = float3(1, .55, .3) * (.0004 * exp2(x * 15.3));            // log ramp, warm
        else if (p.y < 240) c = float3(.8, .9, 1) * (.02 * x);                            // dark linear ramp: where banding would show
        else if (p.y < 320) c = 0;                                                        // black
        else if (p.y < 400) { float i = floor(p.x / 80); c = .002 * exp2(i * 1.5); if (frac(p.x / 80) > .9) c = 0; }   // eight grey patches
    } else {
        float2 q = p - float2(1180, 430); float r = length(q) / 330;                       // a lit limb against black
        float3 n = float3(q / 330, sqrt(saturate(1 - r * r)));
        float l = saturate(dot(n, normalize(float3(-.86, -.25, .3))));
        if (r < 1) c = float3(.95, .6, .35) * l * 1.6;
        c += float3(1, .7, .45) * exp(-abs(r - 1) * 60) * saturate(dot(q / 330, float2(-.9, -.35)) + .1) * 3;
        float2 s = float2(700 + 40 * floor((p.x - 680) / 40), 60);                          // points of 1 px, 2 px, 3 px rising in brightness
        if (p.y < 100 && p.x >= 680 && p.x < 1240) { float i = floor((p.x - 680) / 40); float2 e = abs(p - s); if (max(e.x, e.y) < 1 + floor(i / 5)) c = float3(1, .85, .7) * (2 + 6 * fmod(i, 5)); }
        if (p.y == 560 && p.x > 700 && p.x < 820) c = float3(20, 14, 8);
        float2 m = float2(760 + 30 * k[0].x % 60, 620.5); float2 a = saturate(1 - abs(p + .5 - m)); c += 25 * a.x * a.y;   // a glint drifting by fractions of a pixel
    }
    return float4(c, 1);
}
