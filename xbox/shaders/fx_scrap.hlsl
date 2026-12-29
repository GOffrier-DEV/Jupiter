// build: vs ps
// Torn metal. One index buffer holds a shape many times over; the vertex number gives the copy, the copy's random numbers give a straight path.
float4 gClip[4] : register(c0);
float4 gO       : register(c4);     // where it broke, camera relative, already carried along with the wreck; w size of the break
float4 gX       : register(c5);     // rows: local to world. w: x seconds since, y size left (1..0), z 1 / vertices per copy
float4 gY       : register(c6);
float4 gZ       : register(c7);
float4 gJ       : register(c8);     // side the blast favours, local; w sunlight 0..1 behind the planet
float4 gSunV    : register(c9);     // w vertices per copy
float4 gLight   : register(c10);    // flash, camera relative; w softening radius squared
float4 gLightC  : register(c11);    // w u offset of this break
float4 gSun     : register(c0);     // pixel constants
float4 gSunC    : register(c1);
float4 gSH[3]   : register(c4);
sampler2D gAlbedo : register(s0);
sampler2D gGloss  : register(s1);
struct VO { float4 h : POSITION; float4 n : TEXCOORD0_centroid; float4 v : TEXCOORD1; float4 uv : TEXCOORD2; float4 fl : TEXCOORD3; };
float3x3 turn(float3 a, float g) {
    float s, c; sincos(g, s, c); float3 k = a * (1 - c);
    return float3x3(k.x * a.x + c, k.x * a.y - s * a.z, k.x * a.z + s * a.y, k.x * a.y + s * a.z, k.y * a.y + c, k.y * a.z - s * a.x, k.x * a.z - s * a.y, k.y * a.z + s * a.x, k.z * a.z + c);
}
VO vs(int i : INDEX) {
    float id = floor((i + .5) * gZ.w), t = gX.w; int inst = id, vert = i - id * gSunV.w; float4 mp, mn, hot, uv, ra, rb, rc;
    asm {
        vfetch mp, vert, position0
        vfetch mn, vert, normal0
        vfetch hot, vert, texcoord0
        vfetch uv, vert, texcoord1
        vfetch ra, inst, texcoord2
        vfetch rb, inst, texcoord3
        vfetch rc, inst, texcoord4
    };
    float3 vel = rb.xyz * 5; float lop = lerp(.45, 1.9, smoothstep(-.3, .95, dot(normalize(vel), gJ.xyz)));
    float3 q = ra.xyz * .5 + vel * (lop * t), w0 = gO.xyz + gO.w * float3(dot(gX.xyz, q), dot(gY.xyz, q), dot(gZ.xyz, q));
    float3x3 M = turn(normalize(rc.xyz), rb.w * 40 + t * rc.w * 1.8); float z = gO.w * ra.w * .16 * gY.w;
    float3 w = w0 + mul(M, mp.xyz) * z, N = mul(M, mn.xyz); float4 w1 = float4(w, 1); VO o;
    o.h = float4(dot(gClip[0], w1), dot(gClip[1], w1), dot(gClip[2], w1), dot(gClip[3], w1));
    // the far side of the cloud sits in the shadow of the near side until it thins out
    float side = dot(w0 - gO.xyz, gSunV.xyz) / gO.w, sh = lerp(saturate(.45 + side * 5), 1, saturate(t * .30));
    o.n = float4(N, gJ.w * sh); o.v = float4(-w, mp.w);
    float r7 = frac(rb.w * 7.3), T = (r7 > .66 ? .52 + 1.4 * (r7 - .66) : 0) * exp(-t * (.22 + 1.1 * frac(rb.w * 13.7)));     // a third of them glow along the tear, and cool
    o.uv = float4(uv.x + rb.w * 3 + gLightC.w, uv.y, T, .22 + .95 * frac(rb.w * 23.1));
    float3 l = gLight.xyz - w; float d2 = dot(l, l); o.fl = float4(gLightC.rgb * ((saturate(dot(N, l) * rsqrt(d2)) + .08) / (d2 + gLight.w)), hot.x); return o;
}
float4 ps(float4 nn : TEXCOORD0_centroid, float4 vv : TEXCOORD1, float4 uv : TEXCOORD2, float4 fl : TEXCOORD3) : COLOR0 {
    float3 N = normalize(nn.xyz), H = normalize(normalize(vv.xyz) + gSun.xyz); float ndl = saturate(dot(N, gSun.xyz)) * nn.w;
    float3 alb = tex2D(gAlbedo, uv.xy).rgb * uv.w; float g = tex2D(gGloss, uv.xy).r, e = exp2(2 + 7 * g); float4 n1 = float4(N, 1);
    float3 c = alb * (gSunC.rgb * ndl + saturate(float3(dot(gSH[0], n1), dot(gSH[1], n1), dot(gSH[2], n1))) * vv.w + fl.rgb) + gSunC.rgb * (ndl * (e + 2) * .010 * pow(saturate(dot(N, H)), e));
    float T = uv.z * saturate(fl.w * 4 - 3.3 + g * 1.3); return float4(c + float3(T, T * T * (.16 + .46 * T), T * T * T * T * .40) * (T * T * T * 12), 1);                 // white, orange, dull red
}
