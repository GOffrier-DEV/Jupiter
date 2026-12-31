// Jupiter for Xbox 360. System 1: the frame. System 2: surfaces (uber-shader, baked hull materials, image-based fill).
// FP10 (7e3) + D24FS8 at 1280x720 2xMSAA in two predicated tiles, reversed infinite Z, camera-relative transforms,
// one uber-post pass into a 10-bit front buffer, vsync 60. Links no development-kit-only library.
#include <xtl.h>
#include <xgraphics.h>
#include <stdio.h>
#include "scene.h"

// Debug text, one thread at a time: two that print in the same moment can lock up the console's debug monitor, and with it both threads for good. Every message of Jupiter goes through here
// Only test builds talk, and any build with a file debug.txt next to it: with a debugger that was cut off, the console waits at every message
static volatile LONG printing; static int talks = -1; static void (*heard)(const char*); static void debugText(const char* t)   // heard: film_trial.h writes everything down
{
    if (heard) heard(t);
    if (talks < 0)
#if defined TEST_FILM_MEMORY
        talks = 0;
#elif defined TEST_TAB || defined TEST_PAD || defined TEST_DECODE || defined TEST_READS || defined TEST_PLAYER || defined TEST_PLUGINS || defined TEST_MEDIA || defined TEST_BENCH || defined TEST_SHOTS || defined TEST_TOUR || defined TEST_PROFILE || defined TEST_SYSTEM || defined TEST_DUMP
        talks = 1;
#else
        talks = GetFileAttributesA("game:\\debug.txt") != 0xFFFFFFFF;
#endif
    if (!talks) return; while (InterlockedCompareExchange(&printing, 1, 0)) Sleep(1); __lwsync(); (OutputDebugStringA)(t); __lwsync(); InterlockedExchange(&printing, 0);
}
#define OutputDebugStringA(t) debugText(t)

#include "size.h"
static int outW = 1280, outH = 720;       // the finished picture, in the resolution the console is set to: see size.h. The interface, films and pictures are drawn at this size, in coordinates of 1280x720; the scene stays 1280x720 (at 1920x1080 it would take about 20 ms) and is scaled by the last pass of post.h
enum { W = 1280, H = 720, TILE_H = 384 };   // tile edges must fall on 32-line boundaries
static const float kNear = .01f;

static D3DDevice* dev;
static D3DTexture *front[3], *scene;   // one on screen, one waiting, one being drawn: a slow frame eats into the waiting one instead of being missed
static D3DSurface *hdrRT, *depthRT, *postRT;

// ---- timing: the GPU raises an interrupt when it reaches each marker
static bool ahead = true;                                                                // pictures are drawn ahead of the screen (asynchronous swaps). Direct3D falls back to the other way by itself when the Guide opens or closes, and then the picture tears unless SynchronizeToPresentationInterval was called
static volatile DWORD gpuStart, gpuTicks; static volatile LONG missed, syncSwaps;   // written at interrupt level: integers only, no system calls
static void WINAPI onGpu(DWORD which) { const DWORD t = __mftb32(); if (which) gpuTicks = t - gpuStart; else gpuStart = t; }
static void WINAPI onSwap(D3DSWAPDATA* d) { const LONG late = (LONG)(d->SwapVBlank - d->LastSwapVBlank) - 1; if (late > 0) InterlockedExchangeAdd(&missed, late); if (!(d->Flags & D3DSWAPDATA_ASYNCHRONOUS)) InterlockedIncrement(&syncSwaps); }   // missed: refreshes that showed an old picture. syncSwaps: the GPU stood still until the picture was on the screen; Direct3D does that by itself when the scaler or the gamma changes

#ifdef TEST_FILM_MEMORY
namespace film_test { static void died(const char* what); }
static void die(const char* what) { film_test::died(what); }
#else
static void die(const char* what) { OutputDebugStringA("JUPITER FATAL: "); OutputDebugStringA(what); OutputDebugStringA("\n"); DebugBreak(); }
#endif
#define CHECK(x) do { if (FAILED(x)) die(#x); } while (0)

#include "settings.h"
#include "assets.h"
static Assets assets;
#include "frame.h"
#include "ships.h"
#include "planets.h"
#include "sky.h"
#include "debris.h"
#include "fx.h"
#include "events.h"
#include "post.h"
#include "sys.h"
#include "letters.h"
#include "shell.h"
#include "homebrew_files.h"
#include "package_sign.h"
#include "tab_games.h"
#include "tab_homebrew.h"
#include "tab_media.h"
#include "tab_profile.h"
#include "presence.h"
static D3DPRESENT_PARAMETERS pp;                                                         // how the device was made; the settings change it with the resolution
#include "tab_system.h"
#include "hud.h"
#include "neon_visual.h"
#include "theme.h"
#include "blades.h"
#include "guide_old.h"
#include "sound.h"
#include "film_trial.h"

static void createDevice()
{
    ZeroMemory(&pp, sizeof pp);
    { XVIDEO_MODE m; XGetVideoMode(&m); unsigned w = m.dwDisplayWidth, h = m.dwDisplayHeight; bool wide = m.fIsWideScreen != 0;
      HANDLE f = CreateFileA("game:\\size.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f != INVALID_HANDLE_VALUE) { char t[32]; DWORD n = 0; ReadFile(f, t, sizeof t - 1, &n, NULL); t[n] = 0; CloseHandle(f); unsigned a = 0, b = 0; if (sscanf_s(t, "%ux%u", &a, &b) == 2) { w = a; h = b; wide = strchr(t, 'w') != NULL; } }   // to try a mode without changing the console: a file size.txt with "640x480" or "640x480w" (wide) next to jupiter.xex
      pictureSize(w, h, wide, outW, outH); }
    pp.BackBufferWidth = outW; pp.BackBufferHeight = outH; pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    pp.DisableAutoBackBuffer = TRUE; pp.DisableAutoFrontBuffer = TRUE; pp.EnableAutoDepthStencil = FALSE;
    pp.FrontBufferFormat = D3DFMT_LE_X2R10G10B10;
    Direct3D* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    CHECK(d3d->CreateDevice(0, D3DDEVTYPE_HAL, NULL, 0, &pp, &dev));

    const DWORD color = XGSurfaceSize(W, TILE_H, D3DFMT_A2B10G10R10F_EDRAM, D3DMULTISAMPLE_2_SAMPLES);
    const DWORD depth = XGSurfaceSize(W, TILE_H, D3DFMT_D24FS8, D3DMULTISAMPLE_2_SAMPLES);
    const DWORD hiz = XGHierarchicalZSize(W, TILE_H, D3DMULTISAMPLE_2_SAMPLES);
    char s[160]; sprintf_s(s, "EDRAM tiles: colour %u + depth %u = %u of %u; Hi-Z %u of %u\n", color, depth, color + depth, (UINT)GPU_EDRAM_TILES, hiz, (UINT)GPU_HIERARCHICAL_Z_TILES);
    OutputDebugStringA(s);
    if (color + depth > GPU_EDRAM_TILES || hiz > GPU_HIERARCHICAL_Z_TILES) die("EDRAM layout does not fit");

    D3DSURFACE_PARAMETERS sp; ZeroMemory(&sp, sizeof sp);
    CHECK(dev->CreateRenderTarget(W, TILE_H, D3DFMT_A2B10G10R10F_EDRAM, D3DMULTISAMPLE_2_SAMPLES, 0, FALSE, &hdrRT, &sp));
    sp.Base = color; sp.HierarchicalZBase = 0; sp.HiZFunc = D3DHIZFUNC_GREATER_EQUAL;   // reversed Z keeps Hi-Z working
    CHECK(dev->CreateDepthStencilSurface(W, TILE_H, D3DFMT_D24FS8, D3DMULTISAMPLE_2_SAMPLES, 0, FALSE, &depthRT, &sp));
    ZeroMemory(&sp, sizeof sp);
    CHECK(dev->CreateRenderTarget(outW, outH, D3DFMT_A2B10G10R10, D3DMULTISAMPLE_NONE, 0, FALSE, &postRT, &sp));
    film_memory::target(&scene, W, H, D3DFMT_A16B16G16R16F);
    for (int i = 0; i < 3; i++) CHECK(dev->CreateTexture(outW, outH, 1, 0, D3DFMT_LE_X2R10G10B10, 0, &front[i], NULL));
    dev->SetSwapMode(TRUE); dev->SetSwapCallback(onSwap);
}

static void fillFrame(Frame& f, const Director& d, float dt, WORD pressed, UINT index)
{
    f.prev = f.cam; f.cam = d.camera(); f.dir = &d;
    const float step = len(sub(f.prev.pos, f.cam.pos)); f.moving = index > 0 && d.fl.on && dot(f.prev.f, f.cam.f) > .8f && step < 12; f.rushing = f.moving && step > .25f; f.shutter = min(3.0f, max(1.0f, .04f / max(dt, .001f))); f.time = d.time; f.dt = dt; f.sun = sunDir(); f.index = index; f.pressed = pressed;
    // view axes are the camera basis; w is distance along the view, z is constant, so depth = near / distance
    const Cam& c = f.cam; const float sx = 1 / (c.th * kAspect), sy = 1 / c.th;
    const float clip[16] = { c.r.x * sx, c.r.y * sx, c.r.z * sx, 0,  c.u.x * sy, c.u.y * sy, c.u.z * sy, 0,  0, 0, 0, kNear,  c.f.x, c.f.y, c.f.z, 0 };
    memcpy(f.clip, clip, sizeof clip);
    f.world = 0; float best = 1e9f; for (int i = 0; i < WORLDS; i++) { const float q = len(sub(kPlanets[i].C, c.pos)) / kPlanets[i].R; if (q < best) { best = q; f.world = i; } }
}

static void sceneConstants(const Frame& f)                                              // vertex c0-c3 and pixel c0-c1 mean the same in every scene shader
{
    dev->SetVertexShaderConstantF(0, f.clip, 4);
    const float ps[8] = { f.sun.x, f.sun.y, f.sun.z, 0, kSunColor[0], kSunColor[1], kSunColor[2], 0 }; dev->SetPixelShaderConstantF(0, ps, 2);
}

// Which parts are drawn. Everything, unless a test build switches parts off to find a fault or measure a cost.
enum { P_ships = 1, P_debris = 2, P_fx = 4, P_events = 8, P_planets = 16, P_sky = 32, P_planets_blend = 64, P_debris_blend = 128, P_ships_blend = 256, P_fx_blend = 512, P_events_blend = 1024, P_shadow = 2048, P_hud = 4096 };
#ifndef TEST_PARTS
#define TEST_PARTS 0xffff
#endif
static UINT gParts = TEST_PARTS;
static UINT partsHere()                                                                  // after a film a file could be missing or memory short: what each part needs
{
    using namespace film_memory; static const struct { UINT needs, parts; } k[] = { { SHIPS, P_ships | P_ships_blend | P_shadow }, { SHIPS | DEBRIS, P_debris | P_debris_blend }, { SHIPS | FX, P_fx | P_fx_blend }, { EVENTS, P_events | P_events_blend }, { AIR, P_planets | P_planets_blend }, { SKY, P_sky } };
    UINT p = gParts; if (there != ~0u) for (int i = 0; i < sizeof k / sizeof *k; i++) if ((there & k[i].needs) != k[i].needs) p &= ~k[i].parts; return p;
}

#ifdef TEST_BENCH                                                                       // real cost of every part: whole frame against the frame without it
#ifndef BENCH_HOLD
#define BENCH_HOLD 45
#define BENCH_FIRST 0
#endif
static const struct { const char* name; UINT off, post; } kBench[] = { { "everything", 0 }, { "ships", P_ships | P_ships_blend }, { "shadow map", P_shadow }, { "debris", P_debris | P_debris_blend },
    { "events", P_events | P_events_blend }, { "planet bodies", P_planets }, { "limb and ring", P_planets_blend }, { "sky", P_sky }, { "hud", P_hud }, { "post only", 0xffff },
    { "dust", 0, 1 }, { "lens streaks", 0, 2 }, { "metered iris", 0, 4 } };
// Effects are off while parts are compared, because a hit starting halfway would spoil the difference. Afterwards: hits on, and a run of jumps, for the worst frames.
static void bench(Director& d, float gpuMs, float cpuMs)
{
    enum { N = sizeof kBench / sizeof *kBench, HOLD = BENCH_HOLD, SKIP = HOLD / 4 }; static int n = 0, k = BENCH_FIRST, w = 0, phase = 0; static float sum, cpu, top, full; char s[160];
    if (phase)
    {   // 1: hits running, 8 s a world; 2: a jump every 2 s
        gParts = 0xffff; post::parts = 15; if (n > SKIP) { sum += gpuMs; if (gpuMs > top) top = gpuMs; }
        if (++n == (phase == 1 ? 480 : 120))
        {
            sprintf_s(s, "BENCH %s %d  average %6.2f ms  worst %6.2f ms\n", phase == 1 ? "hits world" : "jump to", w, sum / (n - SKIP - 1), top); OutputDebugStringA(s);
            n = 0; sum = top = 0; if (++w == WORLDS) { w = 0; if (++phase == 3) { phase = 0; OutputDebugStringA("BENCH done\n"); } } if (phase == 2) d.go(w);
        }
        if (phase == 1) { d.tab = w; d.fl.on = false; } if (phase) return;
    }
    if (n >= SKIP) { sum += gpuMs; cpu += cpuMs; if (gpuMs > top) top = gpuMs; }
    if (++n == HOLD)
    {
        const float ms = sum / (HOLD - SKIP); if (!k) full = ms;
        sprintf_s(s, "BENCH world %d %-16s frame %6.2f ms  part %6.2f ms  worst %6.2f  cpu %5.2f\n", w, kBench[k].name, ms, k ? full - ms : 0.0f, top, cpu / (HOLD - SKIP)); OutputDebugStringA(s);
        n = 0; sum = cpu = top = 0; if (++k == N) { k = 0; if (++w == WORLDS) { w = 0; phase = 1; } }
    }
    d.tab = w; d.fl.on = false; gParts = 0xffff & ~kBench[k].off & ~(P_fx | P_fx_blend); post::parts = 15 & ~kBench[k].post;
}
#endif

static void savePicture(D3DTexture* pic, int k)                                          // test builds: the finished picture to game:\shotN.bin, see tools/shot.mjs
{
    dev->BlockUntilIdle(); D3DLOCKED_RECT r; pic->LockRect(0, &r, NULL, D3DLOCK_READONLY); BYTE* b = (BYTE*)XPhysicalAlloc(outW * outH * 4, MAXULONG_PTR, 0, PAGE_READWRITE);
    XGUntileTextureLevel(outW, outH, 0, XGGetGpuFormat(D3DFMT_LE_X2R10G10B10), 0, b, outW * 4, NULL, r.pBits, NULL); pic->UnlockRect(0);
    char s[64]; sprintf_s(s, "game:\\shot%d.bin", k); HANDLE h = CreateFileA(s, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); DWORD got = 0; if (h != INVALID_HANDLE_VALUE) { WriteFile(h, b, outW * outH * 4, &got, NULL); CloseHandle(h); } XPhysicalFree(b);
    sprintf_s(s, "SHOT %d %u bytes\n", k, got); OutputDebugStringA(s);
}

#ifdef TEST_SHOTS                                                                       // every world at rest, then three moments of a jump
#ifndef SHOT_HOLD
#define SHOT_HOLD 300
#endif
static void shots(Director& d, D3DTexture* pic)
{
    static int n = 0, k = 0; static const int at[3] = { 16, 26, 36 };
    if (k > 7) return;
    if (k < 5 ? ++n < SHOT_HOLD : ++n < at[k - 5]) return;
    savePicture(pic, k);
    if (++k < 5) { n = 0; d.tab = k; d.fl.on = false; } else if (k == 5) { n = 0; d.jumps = 0; d.go(0); d.fl.kind = JUMP_STD; }
}
#endif

static void renderScene(const Frame& f)
{
    static const D3DRECT tiles[2] = { { 0, 0, W, TILE_H }, { 0, TILE_H, W, H } };
    const D3DVECTOR4 black = { 0, 0, 0, 1 }; const UINT parts = partsHere();
    dev->SetRenderTarget(0, hdrRT); dev->SetDepthStencilSurface(depthRT);
    dev->BeginTiling(0, 2, tiles, &black, 0.0f, 0);                                     // depth clears to 0 = infinitely far
#define OPAQUE(m) if (parts & P_##m) { stateOpaque(); sceneConstants(f); m::draw(f); }
#define BLEND(m) if (parts & P_##m##_blend) { stateBlend(); sceneConstants(f); m::blend(f); }
    OPAQUE(ships); OPAQUE(debris); OPAQUE(fx); OPAQUE(events); OPAQUE(planets); OPAQUE(sky);   // near to far
    BLEND(planets); BLEND(debris); BLEND(ships); BLEND(fx); BLEND(events);
    post::resolveDepth();
    CHECK(dev->EndTiling(D3DRESOLVE_RENDERTARGET0 | D3DRESOLVE_ALLFRAGMENTS | D3DRESOLVE_CLEARRENDERTARGET | D3DRESOLVE_CLEARDEPTHSTENCIL, NULL, scene, &black, 0.0f, 0, NULL));
}

static volatile LONG leaveAsked;
static void leaveAll()                                                                  // on the worker, before another program starts or the console goes off
{
    plugins::leaving(); homebrew::stop(); InterlockedExchange(&leaveAsked, 1); for (int i = 0; leaveAsked && i < 400; i++) Sleep(10);   // films and pictures must be closed by the thread that draws them
}

extern "C" volatile LONG jupiterFrames[4] = { 0, 0, 0, 0 };                                // drawn, refreshes missed, height of the picture, a film runs: public, so that tests can read them from outside through the map file
#ifdef TEST_FILM_MEMORY
#include "film_memory_test.h"
static bool filmWaits() { return film_test::waits; }
#else
static bool filmWaits() { return media_view::leaving(); }                                 // a film was opened: the scene fades out before it begins
#endif
void __cdecl main()
{
#ifdef TEST_FILM_MEMORY
    film_test::start();
#endif
    film_trial::start(); moment("main"); settings::load(); moment("settings"); presence::first(); createDevice(); moment("device"); loadAssets(assets);
    { char s[96]; sprintf_s(s, "assets on the GPU: %.2f MB, %u ships\n", assets.bytes / 1048576.0f, assets.ships); OutputDebugStringA(s); }
#define LOAD(m) { const DWORD t = GetTickCount(); moment("> " #m); m::load(); char s[64]; sprintf_s(s, "load " #m " %u ms\n", GetTickCount() - t); OutputDebugStringA(s); }
    LOAD(ships); LOAD(planets); LOAD(sky); LOAD(debris); LOAD(fx); LOAD(events); LOAD(post);
    shell::tabs[0] = &tab_games::tab; shell::tabs[1] = &tab_homebrew::tab; shell::tabs[2] = &tab_media::tab; shell::tabs[3] = &tab_profile::tab; shell::tabs[4] = &tab_system::tab;
    plugins::mfParts = &media_supply::parts; plugins::wrap(); shell::onLeave = leaveAll; LOAD(letters); media::load(&pp); LOAD(shell); LOAD(hud); LOAD(blades);
#ifndef TEST_FILM_MEMORY
    LOAD(sound);
#endif
    if (sound::on) media_decoded::engine = sound::engine;
    presence::begin();
    static Director d; d.init(); d.tab = settings::now.tab;
#ifdef TEST_TAB                                                                        // test builds only: tests/xenia.ps1
    d.tab = TEST_TAB;
#endif
    moment("loop"); LARGE_INTEGER freq, last, now; QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&last);
    WORD was = 0; UINT frame = 0; LONG lastMissed = 0; XVIDEO_MODE vm; XGetVideoMode(&vm); const float refresh = vm.RefreshRate > 40 ? vm.RefreshRate : 60; UINT drops = 0; float worst = 0;
    float cpuMs = 0; static WORD scripted;
    for (;;)
    {
        QueryPerformanceCounter(&now); last = now;
        const LONG late = missed - lastMissed; lastMissed += late; const bool dropped = frame > 60 && late > 0; if (dropped) drops += late; jupiterFrames[0] = frame; jupiterFrames[1] = drops; jupiterFrames[2] = outH; jupiterFrames[3] = sys::resting;
        if (film_trial::on) film_trial::frame(late, cpuMs);
        float dt = (1 + late) / refresh; if (dt > .1f) dt = .1f;                       // time follows the refreshes shown, not when the CPU happened to run
        WORD b = 0; SHORT lx = 0, ly = 0; BYTE lt = 0, rt = 0;
        for (DWORD i = 0; i < XUSER_MAX_COUNT; i++) { XINPUT_STATE s; if (XInputGetState(i, &s) != ERROR_SUCCESS) continue; b |= s.Gamepad.wButtons; if (abs(s.Gamepad.sThumbLX) > abs(lx)) lx = s.Gamepad.sThumbLX; if (abs(s.Gamepad.sThumbLY) > abs(ly)) ly = s.Gamepad.sThumbLY; lt = max(lt, s.Gamepad.bLeftTrigger); rt = max(rt, s.Gamepad.bRightTrigger); }
        bool snap = false;
#ifdef TEST_PAD                                                                         // a scripted pad, one key every 20 frames after 2 s: U D < > A B X Y, L R = shoulders, M = start, H = hold A for a second, W = wait a second, S = save the picture, Z V = triggers, J = hold down for 3 s, Q = A and straight on to the next key, G = hold A briefly and save the picture meanwhile
#define QUOTE2(x) #x
#ifndef TEST_STEP                                                                       // frames between keys, and before the first one
#define TEST_STEP 20
#define TEST_WAIT 120
#endif
#define QUOTE(x) QUOTE2(x)
        { static const char script[] = QUOTE(TEST_PAD); static UINT at = 0, n = 0; static char page; static int hold = TEST_WAIT; if (--hold <= 0 && at < sizeof script - 1) { const char k = script[at++]; n = k == 'H' ? 3 * TEST_STEP : k == 'G' ? 28 : k == 'J' ? 180 : min(4, TEST_STEP - 1); hold = k == 'W' ? 3 * TEST_STEP : k == 'H' ? 4 * TEST_STEP : k == 'G' ? 40 : k == 'J' ? 200 : k == 'Q' ? 5 : TEST_STEP; page = k; snap = k == 'S'; static WORD key;
            key = k == 'U' ? XINPUT_GAMEPAD_DPAD_UP : k == 'D' || k == 'J' ? XINPUT_GAMEPAD_DPAD_DOWN : k == '<' ? XINPUT_GAMEPAD_DPAD_LEFT : k == '>' ? XINPUT_GAMEPAD_DPAD_RIGHT : k == 'A' || k == 'H' || k == 'Q' || k == 'G' ? XINPUT_GAMEPAD_A : k == 'B' ? XINPUT_GAMEPAD_B : k == 'X' ? XINPUT_GAMEPAD_X : k == 'Y' ? XINPUT_GAMEPAD_Y : k == 'L' ? XINPUT_GAMEPAD_LEFT_SHOULDER : k == 'R' ? XINPUT_GAMEPAD_RIGHT_SHOULDER : k == 'M' ? XINPUT_GAMEPAD_START : 0; scripted = key; if (at == sizeof script - 1) OutputDebugStringA("PAD script done\n"); } if (page == 'G' && hold == 14) snap = true; if (n) { n--; b |= scripted; if (page == 'Z') lt = 255; if (page == 'V') rt = 255; } }
#endif
        b = shell::pad(b); if (shell::systemUi) lx = ly = lt = rt = 0; WORD hit = b & ~was; was = b; if (neon_visual::shown) { neon_visual::input(hit); hit = b = 0; } else if (hit & XINPUT_GAMEPAD_RIGHT_THUMB && !media::fullscreen() && shell::page(d.tab)->player && neon_visual::can()) { neon_visual::open(); hit = 0; } bool full = media::fullscreen() || neon_visual::shown;
#ifdef TEST_FILM_MEMORY
        full = film_test::step(d, frame);
#endif
        if (film_trial::on) hit |= film_trial::button();
        const bool waits = filmWaits(); if (waits) { hit = b = 0; lx = ly = lt = rt = 0; }
        const bool stay = full || waits || shell::asking();   // a question holds the ship where it is
        const bool plain = blades::wear(); theme::frame(plain); if (plain && frame > 600) old_guide::load(); static bool wasPlain; if (wasPlain && !plain) { ships::shadowDirty = true; post::irisReady = false; } wasPlain = plain;   // another look, without the scene behind it
        if (plain) { d.fl.on = false; if (!stay) blades::turn(d.tab, hit); }
        else { if (!stay && hit & XINPUT_GAMEPAD_LEFT_SHOULDER) d.go(d.tab - 1); if (!stay && hit & XINPUT_GAMEPAD_RIGHT_SHOULDER) d.go(d.tab + 1); }
        if (!full && hit & XINPUT_GAMEPAD_BACK) settings::now.timing ^= 1; bool stats = settings::now.timing != 0;
#ifdef TEST_TOUR
        { static float wait; if ((wait += dt) > 2.5f) { wait = 0; d.go(d.tab + 1); } }
#endif
        d.shake = settings::shake(); post::parts = 15 & ~(settings::now.blur ? 0 : post::SMEAR);
        if (!full) d.step(dt);
#ifdef TEST_BENCH
        bench(d, gpuTicks * (1000.0f / 49875000.0f), cpuMs);
#endif

        const float gpuMs = gpuTicks * (1000.0f / 49875000.0f);
        if (gpuMs > worst && gpuMs < 100) worst = gpuMs;
#ifdef TEST_TOUR
        if (frame > 60 && (dropped || gpuMs > 15.5f)) { char s[96]; sprintf_s(s, "SLOW %.2f ms %s to %d flight %.3f kind %d break %.2f\n", gpuMs, dropped ? "DROP" : "", d.tab, d.fl.on ? d.fl.t : -1.0f, d.fl.kind, ships::breakup().ship >= 0 ? ships::breakup().t : -1.0f); OutputDebugStringA(s); }
#endif

        static Frame f; fillFrame(f, d, dt, hit, frame); f.held = b; f.lx = lx; f.ly = ly; f.lt = lt; f.rt = rt; presence::page = d.tab; shell::pump();                                // update() never calls the GPU except to fill a Stream
        if (film_trial::on) film_trial::gpuBegin(); media::update(f); letters::step(); if (leaveAsked) { media::leave(); InterlockedExchange(&leaveAsked, 0); }
        // In a film nothing may clear, draw or resolve between Swap and media::update: the first drawing after Swap makes the GPU wait for the screen, and a player that decodes on the GPU needs just that time
        if (full || media::fullscreen() || neon_visual::shown) { sound::update(f); if (neon_visual::shown) neon_visual::draw(); else media::draw(f); dev->InsertFence(); /* hands all of it to the GPU now, not after the wait below */ } else {   // full: the button that closed a film must not reach the interface as well
        neon_visual::frame(); if (!plain) { planets::update(f); ships::update(f); debris::update(f); fx::update(f); events::update(f); sky::update(f); } hud::update(f); sound::update(f);
        dev->InsertCallback(D3DCALLBACK_IMMEDIATE, onGpu, 0); bool fresh; const bool sceneHere = film_memory::step(dt, filmWaits(), fresh); if (fresh) { ships::shadowDirty = true; post::irisReady = false; }
        if (sceneHere && !plain)
        {
            if (partsHere() & P_shadow) ships::preScene(f);
            renderScene(f);
            post::render(f, gpuMs, dropped, stats);
        }
        else { dev->SetDepthStencilSurface(NULL); dev->SetRenderTarget(0, postRT); const D3DVIEWPORT9 vp = { 0, 0, outW, outH, 0, 1 }; dev->SetViewport(&vp); dev->Clear(0, NULL, D3DCLEAR_TARGET, 0xff000000, 0, 0); }   // just after a film: the interface on black until the scene's textures are back
        if (gParts & P_hud) hud::draw(f);
        dev->InsertCallback(D3DCALLBACK_IMMEDIATE, onGpu, 1);
        }
        LARGE_INTEGER end; QueryPerformanceCounter(&end); cpuMs = (float)(end.QuadPart - now.QuadPart) * 1000 / freq.QuadPart;
        D3DSWAP_STATUS q; for (dev->QuerySwapStatus(&q); q.EnqueuedCount + 1 >= 3; dev->QuerySwapStatus(&q)) Sleep(sys::resting ? 1 : 0);   // wait for a picture that is no longer on screen
        dev->Resolve(D3DRESOLVE_RENDERTARGET0, NULL, front[frame % 3], NULL, 0, 0, NULL, 0, 0, NULL);
#ifdef TEST_SHOTS
        shots(d, front[frame % 3]); stats = false;
#endif
        media::present();
        if (snap) { static int n; savePicture(front[frame % 3], n++); }
        if (film_trial::on) film_trial::gpuEnd();
        if (!ahead) dev->SynchronizeToPresentationInterval();                            // after the copy, right before the switch: the other way round the switch misses the gap between two refreshes
        dev->Swap(front[frame % 3], NULL); change::frame(); if (!frame) moment("picture");
        { static LONG ui; static DWORD since; static bool was; const DWORD n = GetTickCount(); if (ui != shell::systemUi) { ui = shell::systemUi; since = n; was = true; } if (was && !ui && n - since > 1500) was = false; const bool to = !plain && !ui && !was || change::moved && n - change::moved < 4000; if (to != ahead) { dev->BlockUntilIdle(); dev->SetSwapMode(ahead = to); } }   // in step with the screen: always in the Blades look, which has the time for it, and around the Guide; not while the screen changes its resolution. Only between two pictures, with nothing under way
        if (++frame % 300 == 0) { char s[128]; sprintf_s(s, "frame %u  gpu %.2f ms  worst %.2f ms  cpu %.2f ms  drops %u\n", frame, gpuMs, worst, cpuMs, drops); OutputDebugStringA(s); worst = 0; }
    }
}
