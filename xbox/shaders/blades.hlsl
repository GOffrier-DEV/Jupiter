// build: vs ps
// The shapes of the "Blades" look (src/blades.h): flat outlines with a gradient, some of them turned in space, with one pixel of smoothing round every edge. Colours are display (gamma) values.
sampler2D gRamp : register(s0);                                                         // gradients, one of 256 texels in every row
float4 gX : register(c0); float4 gY : register(c1); float4 gW : register(c2);           // a point of the outline to x, y and distance; x and y in pixels of 1280 x 720, before the division
float4 gU : register(c3); float4 gV : register(c4);                                     // and to the gradient
float4 gEdge : register(c5);                                                            // x = size of one real pixel, 0 = no smoothing (shapes seen at an angle)
struct VO { float4 p : POSITION; float3 k : TEXCOORD0; };
float2 seen(float2 p) { float3 q = float3(p, 1); return float2(dot(gX.xyz, q), dot(gY.xyz, q)) / dot(gW.xyz, q); }
VO vs(float2 p : POSITION0, float4 near2 : TEXCOORD0, float side : TEXCOORD1) {          // near2 = the corners before and after this one; side -.5 = just inside the edge, .5 = just outside
    VO o; float3 q = float3(p, 1); float w = dot(gW.xyz, q); float2 s = float2(dot(gX.xyz, q), dot(gY.xyz, q));
    if (gEdge.x != 0) {
        float2 c = s / w, a = c - seen(near2.xy), b = seen(near2.zw) - c; a = a.yx * float2(1, -1) / max(length(a), 1e-4); b = b.yx * float2(1, -1) / max(length(b), 1e-4);
        s += (a + b) / max(.3, 1 + dot(a, b)) * side * gEdge.x * w;
    }
    o.p = float4(s.x / 640 - w, w - s.y / 360, w - .02, w); o.k = float3(dot(gU.xyz, q), dot(gV.xyz, q), .5 - side); return o;   // depth: what is behind the eye is cut off, nothing else
}
float4 gTint : register(c0);
float4 gHow : register(c1);                                                             // x = row in the texture, y = 1 for a round gradient, z = 1 where blending multiplies: see-through means white there, not black
float4 ps(float3 k : TEXCOORD0) : COLOR0 {
    float q = saturate(gHow.y > .5 ? 2 * length(k.xy - .5) : k.x); float4 c = tex2D(gRamp, float2((q * 255 + .5) / 256, gHow.x)) * gTint; c.a *= saturate(k.z);
    return float4(c.rgb * c.a + gHow.z * (1 - c.a), c.a);
}
