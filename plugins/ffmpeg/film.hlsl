// A decoded picture straight from the decoder's memory: one linear L8 texture whose row holds two rows of the picture. Point samples; the shader does its own bilinear filter
sampler2D gPic : register(s0);
float4 gSize : register(c0);     // 1 / texture width, 1 / texture height, picture row length in bytes, row where chroma begins
float4 gLuma : register(c1);     // picture width, height, chroma width, height
float4 gM0 : register(c2), gM1 : register(c3), gM2 : register(c4);     // YCbCr to RGB, offset in w
struct VO { float4 p : POSITION; float2 uv : TEXCOORD0; };
VO vs(float2 p : POSITION, float2 uv : TEXCOORD0) { VO o; o.p = float4(p, 0, 1); o.uv = uv; return o; }
// pair: rows of more than 4096 bytes. Two of them are more than the 8192 texels a texture may have, so a texel holds two bytes, the first one in its alpha
float at(float x, float y, uniform bool pair)
{
    const float r = floor(y * .5), odd = y - 2 * r, b = x + odd * gSize.z; if (!pair) return tex2Dlod(gPic, float4((b + .5) * gSize.x, (r + .5) * gSize.y, 0, 0)).r;
    const float h = floor(b * .5); const float4 t = tex2Dlod(gPic, float4((h + .5) * gSize.x, (r + .5) * gSize.y, 0, 0)); return b - 2 * h < .5 ? t.a : t.r;
}
float soft(float2 p, float2 n, float x0, float y0, uniform bool pair)          // p in samples, centres at whole numbers
{
    p = clamp(p, 0, n - 1); const float2 i = floor(p), f = p - i, j = min(i + 1, n - 1); return lerp(lerp(at(i.x + x0, i.y + y0, pair), at(j.x + x0, i.y + y0, pair), f.x), lerp(at(i.x + x0, j.y + y0, pair), at(j.x + x0, j.y + y0, pair), f.x), f.y);
}
float4 colour(float2 uv, uniform bool pair)
{
    const float2 p = uv * gLuma.xy - .5, c = float2((p.x) * .5 * (gLuma.z * 2 / gLuma.x), (p.y + .5) * gLuma.w / gLuma.y - .5);        // chroma sits on the left luma column (MPEG-2, H.264)
    const float4 v = float4(soft(p, gLuma.xy, 0, 0, pair), soft(c, gLuma.zw, 0, gSize.w, pair), soft(c, gLuma.zw, gSize.z * .5, gSize.w, pair), 1); return float4(dot(v, gM0), dot(v, gM1), dot(v, gM2), 1);
}
float4 ps(float2 uv : TEXCOORD0) : COLOR0 { return colour(uv, false); }
float4 wide(float2 uv : TEXCOORD0) : COLOR0 { return colour(uv, true); }
float4 pic(float2 uv : TEXCOORD0) : COLOR0 { return tex2D(gPic, uv); }      // a subtitle that is a picture
