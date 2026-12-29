// build: vs ps
// Grit in the air in front of the lens, placed in the view volume by the vertex shader; the only data is one static random vector per grain.
float4 gClip[4] : register(c0);
float4 gR : register(c4);           // view axes scaled to the frame edge at distance 1; w: time
float4 gU : register(c5);           // w: world radius
float4 gF : register(c6);           // w: half height of the frame at distance 1
float4 gMove : register(c7);        // how far the camera travelled, for the streaks of a jump; w: 0 at rest, 1 in flight
float4 gPlanet : register(c8);      // centre - camera, radius
float4 gSunVS : register(c9);
float4 gTint : register(c2);
struct VO { float4 h : POSITION; float3 u : TEXCOORD0; };
VO vs(int i : INDEX) {
    int g = (i + .5) / 4, k = i - g * 4; float4 rnd; asm {
        vfetch rnd, g, position0;
    };
    float2 c = float2(k == 1 || k == 2 ? 1 : -1, k > 1 ? 1 : -1), s = frac(rnd.xy + gR.w * float2(.0016 * (rnd.w - .4), .0011 * (rnd.w - .2))) * 2 - 1;
    float z = (.12 + rnd.z * 1.5) * gU.w; float3 p = (gF.xyz + gR.xyz * s.x + gU.xyz * s.y) * z;
    float4 a = float4(p, 1), b = float4(p + gMove.xyz, 1); float px = gF.w / 360 * z, size = gU.w * lerp(.0007, .0006, gMove.w) * (.35 + rnd.w * rnd.w), w = max(size, 1.15 * px);
    float2 A = float2(dot(gClip[0], a), dot(gClip[1], a)), B = float2(dot(gClip[0], b), dot(gClip[1], b)); float wa = dot(gClip[3], a), wb = dot(gClip[3], b); A /= wa; B /= max(wb, .01);
    float2 d = (B - A) * float2(1.7778, 1), dir = normalize(d + float2(1e-5, 0)); float2 m = (c.x > 0 ? B : A) * float2(1.7778, 1) + (dir * c.x + float2(-dir.y, dir.x) * c.y) * (w / (gF.w * z)); m.x /= 1.7778;
    VO o; o.h = float4(m * wa, dot(gClip[2], a), wa); if (wb < .01) o.h = float4(2, 2, 0, 1);
    float3 q = gPlanet.xyz - p; float t = dot(q, gSunVS.xyz), lit = t > 0 ? smoothstep(.97, 1.03, length(q - gSunVS.xyz * t) / gPlanet.w) : 1;
    // small flat grains: each turns slowly and flashes when a face catches the sun. A grain thinner than a pixel gives less light, not a thinner line.
    float flash = sin(gR.w * (.25 + rnd.x) + rnd.y * 40), glint = .30 + 1.6 * pow(abs(flash), 24), cover = size / w; 
    o.u = float3(c, lit * glint * cover * lerp(cover, 1, gMove.w) * lerp(.05 + .17 * rnd.w * rnd.w, .24, gMove.w) * smoothstep(.12, .22, z / gU.w)); return o;
}
float4 ps(float3 u : TEXCOORD0) : COLOR0 { float d = dot(u.xy, u.xy); float a = saturate(1 - d); return float4(gTint.rgb * (a * a * u.z), 0); }
