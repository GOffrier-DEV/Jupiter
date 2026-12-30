// A decoded picture straight from the decoder's memory: one linear L8 texture whose row holds two rows of the picture. Point samples; the shader does its own bilinear filter
sampler2D gPic : register(s0);
float4 gSize : register(c0);     // 1 / texture width, 1 / texture height, picture row length in bytes, row where chroma begins
float4 gLuma : register(c1);     // picture width, height, chroma width, height
float4 gM0 : register(c2), gM1 : register(c3), gM2 : register(c4);     // YCbCr to RGB, offset in w
struct VO { float4 p : POSITION; float2 uv : TEXCOORD0; };
VO vs(float2 p : POSITION, float2 uv : TEXCOORD0) { VO o; o.p = float4(p, 0, 1); o.uv = uv; return o; }
float at(float x, float y) { const float r = floor(y * .5), odd = y - 2 * r; return tex2Dlod(gPic, float4((x + odd * gSize.z + .5) * gSize.x, (r + .5) * gSize.y, 0, 0)).r; }
float soft(float2 p, float2 n, float x0, float y0)          // p in samples, centres at whole numbers
{
    p = clamp(p, 0, n - 1); const float2 i = floor(p), f = p - i, j = min(i + 1, n - 1); return lerp(lerp(at(i.x + x0, i.y + y0), at(j.x + x0, i.y + y0), f.x), lerp(at(i.x + x0, j.y + y0), at(j.x + x0, j.y + y0), f.x), f.y);
}
float4 ps(float2 uv : TEXCOORD0) : COLOR0
{
    const float2 p = uv * gLuma.xy - .5, c = float2((p.x) * .5 * (gLuma.z * 2 / gLuma.x), (p.y + .5) * gLuma.w / gLuma.y - .5);        // chroma sits on the left luma column (MPEG-2, H.264)
    const float4 v = float4(soft(p, gLuma.xy, 0, 0), soft(c, gLuma.zw, 0, gSize.w), soft(c, gLuma.zw, gSize.z * .5, gSize.w), 1); return float4(dot(v, gM0), dot(v, gM1), dot(v, gM2), 1);
}
float4 pic(float2 uv : TEXCOORD0) : COLOR0 { return tex2D(gPic, uv); }      // a subtitle that is a picture
