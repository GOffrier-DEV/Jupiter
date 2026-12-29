// build: vs ps
// Interface: glyphs from a distance-field atlas, flat shapes and small pictures, all in one batch. Colours are display (gamma) values, straight alpha.
sampler2D gAtlas : register(s0);
sampler2D gSheet : register(s1);
struct VO { float4 p : POSITION; float2 uv : TEXCOORD0; float4 c : COLOR0; float2 k : TEXCOORD1; };
VO vs(float2 p : POSITION, float2 uv : TEXCOORD0, float4 c : COLOR0, float2 k : TEXCOORD1) {   // p in 720p pixels, pixel centres at .5
    VO o; o.p = float4((p.x - .5) / 640 - 1, 1 - (p.y - .5) / 360, 0, 1); o.uv = uv; o.c = c; o.k = k; return o;
}
float4 ps(float2 uv : TEXCOORD0, float4 c : COLOR0, float2 k : TEXCOORD1) : COLOR0 {
    float4 t = tex2D(gSheet, uv); t.rgb *= c.rgb; t.a *= c.a;
    c.a *= saturate((tex2D(gAtlas, uv).r - .5) * k.x + k.y); return k.y > 1.9 ? t : c;      // k = edge gain and bias: sharp glyph, soft halo or flat fill; bias 2 = picture
}
