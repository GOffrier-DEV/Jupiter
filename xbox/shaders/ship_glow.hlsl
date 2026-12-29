// build: vs vs_jet:JET=1 ps
// Hot nozzles: throat disc and bell wall seen from behind, and a small lens bloom around the exit. Additive. No exhaust, no trail.
float4 gClip[4]  : register(c0);
float4 gWorld[3] : register(c4);
float4 gRight    : register(c8);    // camera axes, w brightness
float4 gUp       : register(c9);
float4 gJet[27]  : register(c16);
struct VI { float4 p : POSITION; float4 q : TEXCOORD0; };   // object position, instance; corner xy (halo only), kind (0 halo 1 throat 2 wall), halo radius
struct VO { float4 h : POSITION; float4 q : TEXCOORD0; };
VO vs(VI i) {
    float4 p = float4(i.p.xyz, 1);
#if JET
    float4 W0 = gJet[i.p.w], W1 = gJet[i.p.w + 1], W2 = gJet[i.p.w + 2];
#else
    float4 W0 = gWorld[0], W1 = gWorld[1], W2 = gWorld[2];
#endif
    float3 w = float3(dot(W0, p), dot(W1, p), dot(W2, p)), ax = float3(W0.z, W1.z, W2.z); float s = length(ax), halo = i.q.z < .5;
    float back = dot(w, ax) / (length(w) * s);                                      // 1 = looking straight into the nozzle
    w += (gRight.xyz * i.q.x + gUp.xyz * i.q.y) * (i.q.w * s * halo);
    float4 w1 = float4(w, 1); VO o; o.h = float4(dot(gClip[0], w1), dot(gClip[1], w1), dot(gClip[2], w1), dot(gClip[3], w1));
    o.q = float4(i.q.xyz, gRight.w * (halo ? saturate(back * .6 + .62) : 1)); return o;
}
float4 ps(float4 q : TEXCOORD0) : COLOR0 {
    float d = saturate(1 - dot(q.xy, q.xy)); float3 c;
    float g = d * d * d; float3 halo = float3(.62, .80, 1) * (g * .16 + g * g * g * 1.7);
    float3 throat = lerp(float3(1.6, .50, .16), float3(5.2, 5.9, 7.0), d);
    float3 wall = lerp(float3(.10, .02, .006), float3(1.5, .55, .22), d * d);
    c = q.z < .5 ? halo : q.z < 1.5 ? throat : wall;
    return float4(c * q.w, 0);
}
