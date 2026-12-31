// build: vs ps
// Interface: glyphs from a distance-field atlas, flat shapes and small pictures, all in one batch. Colours are display (gamma) values, straight alpha.
sampler2D gAtlas : register(s0);
sampler2D gSheet : register(s1);
sampler2D gMore : register(s2);                                                         // letters that atlas lacks (letters.h); its places are 2 to the right
sampler2D gCover : register(s3);                                                        // the picture of the song, for pictures 2 to the right
struct VO { float4 p : POSITION; float2 uv : TEXCOORD0; float4 c : COLOR0; float2 k : TEXCOORD1; };
VO vs(float2 p : POSITION, float2 uv : TEXCOORD0, float4 c : COLOR0, float2 k : TEXCOORD1) {   // p in 720p pixels whatever the size of the screen; D3DRS_HALFPIXELOFFSET is on, so 0 is its edge
    VO o; o.p = float4(p.x / 640 - 1, 1 - p.y / 360, 0, 1); o.uv = uv; o.c = c; o.k = k; return o;
}
float4 ps(float2 uv : TEXCOORD0, float4 c : COLOR0, float2 k : TEXCOORD1) : COLOR0 {
    float4 t = uv.x > 1.5 ? tex2D(gCover, uv - float2(2, 0)) : tex2D(gSheet, uv); t.rgb *= c.rgb; t.a *= c.a;
    c.a *= saturate(((uv.x > 1.5 ? tex2D(gMore, uv - float2(2, 0)).r : tex2D(gAtlas, uv).r) - .5) * k.x + k.y); return k.y > 1.9 ? t : c;      // k = edge gain and bias: sharp glyph, soft halo or flat fill; bias 2 = picture
}
