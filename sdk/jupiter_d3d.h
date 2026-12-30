// The Direct3D functions a plugin may use on Jupiter's device. A plugin must not link d3d9.lib: that would be a second Direct3D with a state of its own on the same device.
// Jupiter fills a table in this order (JupiterFilmHost.d3d), jupiter_d3d.cpp in the plugin forwards every name to it. New names go to the end.
#define JUPITER_D3D(F) \
    F(D3DDevice_BeginExport) F(D3DDevice_EndExport) F(D3DDevice_CreatePixelShader) F(D3DDevice_CreateVertexShader) F(D3DDevice_CreateVertexDeclaration) F(D3DDevice_DrawVertices) F(D3DDevice_DrawVerticesUP) \
    F(D3DDevice_GetViewport) F(D3DDevice_InsertFence) F(D3DDevice_IsFencePending) F(D3DDevice_InvalidateGpuCache) F(D3DDevice_BlockUntilIdle) F(D3DDevice_SetPixelShader) F(D3DDevice_SetVertexShader) \
    F(D3DDevice_SetPixelShaderConstantFN) F(D3DDevice_SetVertexShaderConstantFN) F(D3DDevice_SetShaderGPRAllocation) F(D3DDevice_SetStreamSource) F(D3DDevice_SetTexture) F(D3DDevice_SetVertexDeclaration) \
    F(D3DDevice_SetRenderState_AlphaBlendEnable) F(D3DDevice_SetRenderState_SrcBlend) F(D3DDevice_SetRenderState_DestBlend) F(D3DDevice_SetRenderState_CullMode) F(D3DDevice_SetRenderState_ZEnable) \
    F(D3DDevice_SetSamplerState_MagFilter) F(D3DDevice_SetSamplerState_MinFilter) F(D3DResource_GetType) F(D3DResource_Release) \
    F(XGOffsetBaseTextureAddress) F(XGOffsetResourceAddress) F(XGSetTextureHeader) F(XGSetTextureHeaderEx) F(XGSetVertexBufferHeader)
#define JUPITER_D3D_ONE(n) + 1
enum { JUPITER_D3D_COUNT = 0 JUPITER_D3D(JUPITER_D3D_ONE) };
