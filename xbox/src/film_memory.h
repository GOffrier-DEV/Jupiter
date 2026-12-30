// While a film plays, the scene is not drawn, and the film needs its memory. This is the list of what can go: every texture that comes from a file in media, and the scene's render targets.
// Render thread: release() before a player opens a film, restore() after it closed, step() in every frame that is not a film's. Three threads bring it back: one reads, two unpack.
// The scene fades out before a film (step's "leave", then dark()) and fades in again only when everything is back and a few pictures were drawn unseen: nothing appears later. The interface is there all the time.
// The texture objects stay, only their memory goes, so nobody's pointers change. What could not be read stays away until after the next film: its bit in "there" is off, and main.cpp and planets.h leave it out.
#pragma once
namespace film_memory
{
enum { SHIPS = 1, AIR = 2, SKY = 4, DEBRIS = 8, FX = 16, EVENTS = 32, PLANET = 64 /* << world */ };
static const struct { const char* name; UINT part; } kParts[] = { { "hull", SHIPS }, { "env", SHIPS }, { "ship_detail", SHIPS }, { "atmosphere", AIR }, { "sky", SKY }, { "debris", DEBRIS }, { "fx", FX }, { "event", EVENTS }, { "planet0", PLANET }, { "planet1", PLANET << 1 }, { "planet2", PLANET << 2 }, { "planet3", PLANET << 3 }, { "planet4", PLANET << 4 } };
enum State { GONE, HERE, LOST };                                                         // LOST: missing or no memory, until after the next film
struct Source { char path[48]; UINT part; DWORD size; int first, count; volatile LONG state; BYTE* file; volatile LONG got, holds, bad; };   // file: its data while it is unpacked, got: bytes read so far, holds: the reader and every texture still to be unpacked
struct Piece { D3DBaseTexture* tex; BYTE* mem; DWORD at; UINT kind, w, h, levels, bytes, base; int of; };
struct Target { D3DTexture** at; UINT w, h; DWORD usage; D3DFORMAT format; };
static Source source[24]; static Piece piece[128]; static Target target_[24]; static int sources, pieces, targets;
static const char* openPath; static const BYTE* openFile; static DWORD openSize;         // the file that is being loaded at the start: see readFile
enum { THREADS = 3, READ = 1 << 20, AHEAD = 32 << 20, HIDDEN = 12, HIDDEN_MOST = 40, CLEAN = 5 };   // bytes read at once; how much file data may wait to be unpacked; pictures drawn unseen, at most, and how many of the last must have come in time
static const float FADE_IN = .7f, FADE_OUT = .2f; static DWORD patience = 5000;          // how long loading waits for memory in all
static UINT there = ~0u; static bool away, back = true, running, settled = true; static int hidden, clean; static float level = 1, fade = 1;   // back: the scene is drawn; settled: also shown. level goes evenly from 0 to 1, fade is what post.h multiplies the light with
static HANDLE thread[THREADS]; static volatile LONG cancel, next_, ahead, until; static DWORD began, readIn;

// ---- textures: file data to GPU memory. One allocation holding the base level followed by the mips, tiled level by level (the SDK's SimpleTexture layout)
enum { CUBE = 5, CUBE_DXT5 };                                                            // 0 PWL-gamma colour, 1 normals, 2 mask, 3 DXT5 linear, 4 DXT1 linear, then the cubes
static bool fill(Piece& p, const BYTE* src)                                              // false: no memory
{
    static const D3DFORMAT fmt[7] = { (D3DFORMAT)MAKESRGBFMT(D3DFMT_DXT1), D3DFMT_DXN, D3DFMT_DXT5A, D3DFMT_DXT5, D3DFMT_DXT1, D3DFMT_A8R8G8B8, D3DFMT_DXT5 };
    const bool cube = p.kind >= CUBE; const D3DFORMAT f = fmt[p.kind]; const UINT cell = p.kind == CUBE ? 1 : 4, size = p.kind == CUBE ? 4 : p.kind == 1 || p.kind == 3 || p.kind == CUBE_DXT5 ? 16 : 8; UINT base, mip;
    if (cube) XGSetCubeTextureHeaderEx(p.w, p.levels, 0, f, 0, 0, 0, XGHEADER_CONTIGUOUS_MIP_OFFSET, (D3DCubeTexture*)p.tex, &base, &mip); else XGSetTextureHeaderEx(p.w, p.h, p.levels, 0, f, 0, 0, 0, XGHEADER_CONTIGUOUS_MIP_OFFSET, 0, (D3DTexture*)p.tex, &base, &mip);
    BYTE* mem = (BYTE*)XPhysicalAlloc(base + mip, MAXULONG_PTR, 4096, PAGE_READWRITE | PAGE_WRITECOMBINE); if (!mem) return false; p.mem = mem; p.bytes = base + mip; p.base = base;
    for (UINT l = 0; l < p.levels; l++) for (UINT s = 0; s < (cube ? 6u : 1u); s++)
    {
        const UINT rows = (max(1u, p.h >> l) + cell - 1) / cell, pitch = (max(1u, p.w >> l) + cell - 1) / cell * size;
        XGTileTextureLevel(p.w, p.h, l, XGGetGpuFormat(f), 0, mem + (l ? base : 0) + XGGetMipLevelOffset(p.tex, s, l), NULL, src, pitch, NULL); src += pitch * rows;
    }
    XGOffsetResourceAddress(p.tex, mem); return true;
}
static UINT dataSize(const Piece& p) { const UINT cell = p.kind == CUBE ? 1 : 4, size = p.kind == CUBE ? 4 : p.kind == 1 || p.kind == 3 || p.kind == CUBE_DXT5 ? 16 : 8; UINT n = 0; for (UINT l = 0; l < p.levels; l++) n += (max(1u, p.h >> l) + cell - 1) / cell * ((max(1u, p.w >> l) + cell - 1) / cell) * size; return p.kind >= CUBE ? n * 6 : n; }
static UINT add(D3DBaseTexture* t, const BYTE*& src, UINT kind, UINT w, UINT h, UINT levels)   // at the start: a texture of the file read last. Returns its bytes on the GPU
{
    if (!sources || strcmp(source[sources - 1].path, openPath))
    {
        if (sources == sizeof source / sizeof *source) die("film_memory: files"); Source& s = source[sources++]; ZeroMemory(&s, sizeof s); strncpy_s(s.path, openPath, _TRUNCATE); s.size = openSize; s.first = pieces; s.count = 0; s.state = HERE; s.part = 0;
        const char* leaf = strrchr(openPath, '\\') + 1; for (int i = 0; i < sizeof kParts / sizeof *kParts; i++) if (!strncmp(leaf, kParts[i].name, strlen(kParts[i].name))) s.part = kParts[i].part; if (!s.part) die(openPath);
    }
    if (pieces == sizeof piece / sizeof *piece) die("film_memory: textures"); Piece& p = piece[pieces++]; source[sources - 1].count++; p.tex = t; p.at = (DWORD)(src - openFile); p.kind = kind; p.w = w; p.h = h; p.levels = levels; p.of = sources - 1;
    if (!fill(p, src)) die("texture memory"); src += dataSize(p); return p.bytes;
}

// ---- render targets the film does not need
static bool make(const Target& t)
{
    if (*t.at) return true; if (FAILED(dev->CreateTexture(t.w, t.h, 1, t.usage, t.format, 0, t.at, NULL))) { *t.at = NULL; return false; }
    if (t.w <= 32) { D3DLOCKED_RECT r; if (SUCCEEDED((*t.at)->LockRect(0, &r, NULL, 0))) { memset(r.pBits, 0, r.Pitch * t.h); (*t.at)->UnlockRect(0); } }   // the exposure starts from what is in there
    return true;
}
static void target(D3DTexture** at, UINT w, UINT h, D3DFORMAT format, DWORD usage = 0) { if (targets == sizeof target_ / sizeof *target_) die("film_memory: targets"); const Target t = { at, w, h, usage, format }; *at = NULL; target_[targets++] = t; if (!make(t)) die("render target"); }

// ---- the way back
static bool wait()                                                                       // no memory now: false when we have waited long enough
{
    if (cancel) return false; const DWORD now = GetTickCount(); InterlockedCompareExchange(&until, (LONG)(now + patience) | 1, 0); if ((LONG)(now - (DWORD)until) >= 0) return false; Sleep(50); return !cancel;
}
static void let(Source& s)                                                               // the last one who needs the file's data clears up
{
    __lwsync(); if (InterlockedDecrement(&s.holds)) return; __lwsync(); if (s.file) { XPhysicalFree(s.file); s.file = NULL; InterlockedExchangeAdd(&ahead, -(LONG)s.size); }
    if (s.bad) for (int i = s.first; i < s.first + s.count; i++) if (piece[i].mem) { XPhysicalFree(piece[i].mem); piece[i].mem = NULL; } __lwsync(); InterlockedExchange(&s.state, s.bad ? LOST : HERE);
}
static bool read(Source& s, bool direct)                                                 // direct: past the system's file cache, straight into our memory
{
    HANDLE f = CreateFileA(s.path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, direct ? FILE_FLAG_NO_BUFFERING : FILE_FLAG_SEQUENTIAL_SCAN, NULL); if (f == INVALID_HANDLE_VALUE) return false; bool ok = GetFileSize(f, NULL) == s.size;
    if (s.got) SetFilePointer(f, s.got, NULL, FILE_BEGIN);
    while (ok && (DWORD)s.got < s.size && !cancel) { const DWORD left = s.size - s.got, n = min(left, (DWORD)READ); DWORD got = 0; ok = ReadFile(f, s.file + s.got, direct ? (n + 4095) & ~4095u : n, &got, NULL) && got >= n; if (ok) { __lwsync(); InterlockedExchangeAdd(&s.got, n); } }
    CloseHandle(f); return ok;
}
static DWORD WINAPI reader(void*)
{
    for (int i = 0; i < sources && !cancel; i++)
    {
        Source& s = source[i]; while (ahead && ahead + s.size > AHEAD && !cancel) Sleep(1); BYTE* b; while ((b = (BYTE*)XPhysicalAlloc((s.size + 4095) & ~4095u, MAXULONG_PTR, 4096, PAGE_READWRITE)) == NULL && wait()) {}
        if (cancel) { if (b) XPhysicalFree(b); break; } if (b) { InterlockedExchangeAdd(&ahead, s.size); s.file = b; } if (!b || (!read(s, true) && !read(s, false))) InterlockedExchange(&s.bad, 1); let(s);
    }
    readIn = GetTickCount() - began; return 0;
}
static DWORD WINAPI unpacker(void*)
{
    for (;;)
    {
        const LONG i = InterlockedIncrement(&next_) - 1; if (cancel || i >= pieces) return 0; Piece& p = piece[i]; Source& s = source[p.of]; const LONG end = p.at + dataSize(p);
        while (s.got < end && !s.bad) { if (cancel) return 0; Sleep(1); } __lwsync();
        while (!s.bad && !fill(p, s.file + p.at)) if (!wait()) { if (cancel) return 0; InterlockedExchange(&s.bad, 1); } let(s);
    }
}
static void say(const char* what, DWORD since) { MEMORYSTATUS m; m.dwLength = sizeof m; GlobalMemoryStatus(&m); char t[128]; sprintf_s(t, "film memory: %s, %u ms, %u MB free\n", what, GetTickCount() - since, (UINT)(m.dwAvailPhys >> 20)); OutputDebugStringA(t); }
static void join() { for (int i = 0; i < THREADS; i++) if (thread[i]) { WaitForSingleObject(thread[i], INFINITE); CloseHandle(thread[i]); thread[i] = NULL; } running = false; cancel = 0; }
static void clear()                                                                      // nothing of the textures is left. No thread runs
{
    for (int i = 0; i < pieces; i++) if (piece[i].mem) { XPhysicalFree(piece[i].mem); piece[i].mem = NULL; }
    for (int i = 0; i < sources; i++) { Source& s = source[i]; if (s.file) { XPhysicalFree(s.file); s.file = NULL; } s.state = GONE; s.got = s.bad = 0; s.holds = s.count + 1; } next_ = ahead = until = 0;
}
static void begin()                                                                      // the targets first: they are large, and the scene cannot do without them. What fails here is tried again in the next frame
{
    static const struct { LPTHREAD_START_ROUTINE run; DWORD on; int priority; } k[THREADS] = { { reader, 4, THREAD_PRIORITY_NORMAL }, { unpacker, 5, THREAD_PRIORITY_NORMAL }, { unpacker, 3, THREAD_PRIORITY_BELOW_NORMAL } };   // music is decoded on 3 and goes first
    for (int i = 0; i < targets; i++) if (!make(target_[i])) return; bool ok = true; for (int i = 0; i < THREADS; i++) if ((thread[i] = CreateThread(NULL, 64 * 1024, k[i].run, NULL, CREATE_SUSPENDED, NULL)) == NULL) ok = false; cancel = !ok;
    for (int i = 0; i < THREADS; i++) if (thread[i]) { XSetThreadProcessor(thread[i], k[i].on); SetThreadPriority(thread[i], k[i].priority); ResumeThread(thread[i]); } if (ok) running = true; else { join(); clear(); }
}
static bool dark() { return !back || level <= 0; }                                       // nothing of the scene is seen: a film may begin
static void release()
{
    if (away) return; const DWORD t = GetTickCount(); if (running) { cancel = 1; join(); }
    for (int i = 0; i < 16; i++) dev->SetTexture(i, NULL); dev->BlockUntilIdle(); clear();
    for (int i = 0; i < targets; i++) if (*target_[i].at) { (*target_[i].at)->Release(); *target_[i].at = NULL; } there = 0; away = true; back = settled = false; level = fade = 0; say("given to the film", t);
}
static void restore() { if (!away) return; away = false; began = GetTickCount(); begin(); }
// Before the scene is drawn. False: not yet, only the interface. leave: a film waits until dark(). "fresh" is true once, when the targets hold nothing from the frames before
static bool step(float dt, bool leave, bool& fresh)
{
    fresh = false; if (away) restore();
    if (!back)
    {
        if (!running) { begin(); return false; } if (WaitForMultipleObjects(THREADS, thread, TRUE, 0) == WAIT_TIMEOUT) return false; join();
        UINT lost = 0; for (int i = 0; i < sources; i++) if (source[i].state != HERE) lost |= source[i].part; for (int i = 0; i < pieces; i++) if (piece[i].mem) dev->InvalidateGpuCache(piece[i].mem, piece[i].bytes, 0);   // the GPU's caches may still hold what was at these addresses
        there = ~lost; back = fresh = true; hidden = clean = 0; say(lost ? "everything is back but what could not be read" : "everything is back", began);
    }
    if (settled || leave) level = leave ? max(0.0f, level - dt / FADE_OUT) : min(1.0f, level + dt / FADE_IN);
    else { hidden++; clean = dt < .025f ? clean + 1 : 0; settled = hidden >= HIDDEN && clean >= CLEAN || hidden >= HIDDEN_MOST; }   // exposure and glow settle, and what the first picture costs is over before anything is seen
    fade = level >= 1 ? 1 : powf(level * level * (3 - 2 * level), 1.5f); return true;    // light, not picture values: the power makes it look even
}
}
