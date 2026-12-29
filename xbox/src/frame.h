// What every module is given each frame. Modules only read it.
#pragma once
struct Frame
{
    __declspec(align(16)) float clip[16];   // rows for c0..c3 of every vertex shader: camera-relative position -> clip, reversed infinite Z
    Cam cam; const Director* dir;           // dir->fl.on is true during a jump, dir->tab is the selected world
    int world;                              // nearest world to the camera
    float time, dt; V3 sun; UINT index;     // time in seconds since start, index counts frames
    Cam prev; bool moving, rushing; float shutter;   // camera of the previous frame; moving = in flight and not across a cut; rushing = so fast that the blur hides detail, use cheap shaders; shutter = how many frames of movement the film sees
    WORD held; SHORT lx, ly; BYTE lt, rt;   // all pads together: buttons down now, left stick, triggers
    WORD pressed;                           // XINPUT_GAMEPAD_* bits that went down this frame (LB, RB and Back are taken)
};
// The state every module may assume when its draw() or blend() starts. Whatever else a module needs, it sets itself.
static void stateOpaque()
{
    dev->SetRenderState(D3DRS_ZENABLE, TRUE); dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE); dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_GREATEREQUAL); dev->SetRenderState(D3DRS_HIZENABLE, D3DHIZ_AUTOMATIC);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_CW); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_HIGHPRECISIONBLENDENABLE, FALSE);
}
static void stateBlend()                    // premultiplied: rgb is added, alpha hides what is behind; additive = alpha 0
{
    stateOpaque(); dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE); dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->SetRenderState(D3DRS_HIGHPRECISIONBLENDENABLE, TRUE);     // 7e3 and 10:10:10:2 targets only do opaque and additive without it: hard steps and wrong colours on the console, fine in Xenia
}
