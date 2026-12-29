// build: vs ps ps_pic:PICTURE=1
// Full-screen media: pictures, film frames, the time line and its text. Colours are display (gamma) values, straight alpha.
sampler2D gTex : register(s0);
struct VO { float4 p : POSITION; float2 uv : TEXCOORD0; float4 c : COLOR0; float2 k : TEXCOORD1; };
VO vs(float2 p : POSITION, float2 uv : TEXCOORD0, float4 c : COLOR0, float2 k : TEXCOORD1) {   // p in 720p pixels whatever the size of the screen; D3DRS_HALFPIXELOFFSET is on, so 0 is its edge
    VO o; o.p = float4(p.x / 640 - 1, 1 - p.y / 360, 0, 1); o.uv = uv; o.c = c; o.k = k; return o;
}
#ifdef PICTURE
float4 ps(float2 uv : TEXCOORD0, float4 c : COLOR0) : COLOR0 { return float4(tex2D(gTex, uv).rgb * c.rgb, c.a); }
#else
float4 ps(float2 uv : TEXCOORD0, float4 c : COLOR0, float2 k : TEXCOORD1) : COLOR0 {
    c.a *= saturate((tex2D(gTex, uv).r - .5) * k.x + k.y); return c;
}
#endif
