// Written by jupiter_d3d.mjs. Compiled into a plugin that draws: every function jumps to Jupiter's own, see jupiter_d3d.h. The registers with the parameters are not touched, so no parameter is named here (d3d9.h must not be included)
#include "jupiter_d3d.h"
extern "C" const void* jupiterD3d[JUPITER_D3D_COUNT] = { 0 };
#define PLACE(n) AT_##n,
enum Place { JUPITER_D3D(PLACE) JUPITER_D3D_END };
typedef char at_D3DDevice_BeginExport[AT_D3DDevice_BeginExport == 0 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_BeginExport()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 0(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_EndExport[AT_D3DDevice_EndExport == 1 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_EndExport()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 4(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_CreatePixelShader[AT_D3DDevice_CreatePixelShader == 2 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_CreatePixelShader()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 8(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_CreateVertexShader[AT_D3DDevice_CreateVertexShader == 3 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_CreateVertexShader()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 12(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_CreateVertexDeclaration[AT_D3DDevice_CreateVertexDeclaration == 4 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_CreateVertexDeclaration()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 16(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_DrawVertices[AT_D3DDevice_DrawVertices == 5 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_DrawVertices()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 20(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_DrawVerticesUP[AT_D3DDevice_DrawVerticesUP == 6 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_DrawVerticesUP()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 24(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_GetViewport[AT_D3DDevice_GetViewport == 7 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_GetViewport()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 28(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_InsertFence[AT_D3DDevice_InsertFence == 8 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_InsertFence()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 32(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_IsFencePending[AT_D3DDevice_IsFencePending == 9 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_IsFencePending()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 36(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_InvalidateGpuCache[AT_D3DDevice_InvalidateGpuCache == 10 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_InvalidateGpuCache()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 40(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_BlockUntilIdle[AT_D3DDevice_BlockUntilIdle == 11 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_BlockUntilIdle()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 44(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetPixelShader[AT_D3DDevice_SetPixelShader == 12 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetPixelShader()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 48(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetVertexShader[AT_D3DDevice_SetVertexShader == 13 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetVertexShader()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 52(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetPixelShaderConstantFN[AT_D3DDevice_SetPixelShaderConstantFN == 14 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetPixelShaderConstantFN()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 56(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetVertexShaderConstantFN[AT_D3DDevice_SetVertexShaderConstantFN == 15 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetVertexShaderConstantFN()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 60(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetShaderGPRAllocation[AT_D3DDevice_SetShaderGPRAllocation == 16 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetShaderGPRAllocation()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 64(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetStreamSource[AT_D3DDevice_SetStreamSource == 17 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetStreamSource()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 68(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetTexture[AT_D3DDevice_SetTexture == 18 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetTexture()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 72(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetVertexDeclaration[AT_D3DDevice_SetVertexDeclaration == 19 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetVertexDeclaration()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 76(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetRenderState_AlphaBlendEnable[AT_D3DDevice_SetRenderState_AlphaBlendEnable == 20 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetRenderState_AlphaBlendEnable()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 80(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetRenderState_SrcBlend[AT_D3DDevice_SetRenderState_SrcBlend == 21 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetRenderState_SrcBlend()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 84(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetRenderState_DestBlend[AT_D3DDevice_SetRenderState_DestBlend == 22 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetRenderState_DestBlend()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 88(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetRenderState_CullMode[AT_D3DDevice_SetRenderState_CullMode == 23 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetRenderState_CullMode()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 92(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetRenderState_ZEnable[AT_D3DDevice_SetRenderState_ZEnable == 24 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetRenderState_ZEnable()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 96(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetSamplerState_MagFilter[AT_D3DDevice_SetSamplerState_MagFilter == 25 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetSamplerState_MagFilter()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 100(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DDevice_SetSamplerState_MinFilter[AT_D3DDevice_SetSamplerState_MinFilter == 26 ? 1 : -1]; extern "C" __declspec(naked) void D3DDevice_SetSamplerState_MinFilter()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 104(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DResource_GetType[AT_D3DResource_GetType == 27 ? 1 : -1]; extern "C" __declspec(naked) void D3DResource_GetType()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 108(r11)
        mtctr r11
        bctr
    }
}
typedef char at_D3DResource_Release[AT_D3DResource_Release == 28 ? 1 : -1]; extern "C" __declspec(naked) void D3DResource_Release()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 112(r11)
        mtctr r11
        bctr
    }
}
typedef char at_XGOffsetBaseTextureAddress[AT_XGOffsetBaseTextureAddress == 29 ? 1 : -1]; extern "C" __declspec(naked) void XGOffsetBaseTextureAddress()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 116(r11)
        mtctr r11
        bctr
    }
}
typedef char at_XGOffsetResourceAddress[AT_XGOffsetResourceAddress == 30 ? 1 : -1]; extern "C" __declspec(naked) void XGOffsetResourceAddress()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 120(r11)
        mtctr r11
        bctr
    }
}
typedef char at_XGSetTextureHeader[AT_XGSetTextureHeader == 31 ? 1 : -1]; extern "C" __declspec(naked) void XGSetTextureHeader()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 124(r11)
        mtctr r11
        bctr
    }
}
typedef char at_XGSetTextureHeaderEx[AT_XGSetTextureHeaderEx == 32 ? 1 : -1]; extern "C" __declspec(naked) void XGSetTextureHeaderEx()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 128(r11)
        mtctr r11
        bctr
    }
}
typedef char at_XGSetVertexBufferHeader[AT_XGSetVertexBufferHeader == 33 ? 1 : -1]; extern "C" __declspec(naked) void XGSetVertexBufferHeader()
{
    __asm {
        lau r11, jupiterD3d
        lal r11, r11, jupiterD3d
        lwz r11, 132(r11)
        mtctr r11
        bctr
    }
}
