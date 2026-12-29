// build: vs
// Depth of the hero ship seen from the sun. Drawn with no pixel shader, which doubles the fill rate.
float4 gLight[3] : register(c0);    // camera-relative position -> clip x, y, z
float4 gWorld[3] : register(c4);
float4 vs(float4 i : POSITION) : POSITION {
    float4 p = float4(i.xyz * 1.4, 1), w = float4(dot(gWorld[0], p), dot(gWorld[1], p), dot(gWorld[2], p), 1);
    return float4(dot(gLight[0], w), dot(gLight[1], w), dot(gLight[2], w), 1);
}
