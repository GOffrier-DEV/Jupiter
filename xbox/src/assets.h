// Loads media/*.bin written by tools/bake.mjs. Files are already big-endian; textures are tiled here, once, at start-up.
#pragma once
// Buffers and textures live in write-combined memory. XMemCpy/XMemSet use dcbz128 there, which faults on the console but not in Xenia.
#pragma deprecated(XMemCpy, XMemCpy128, XMemSet, XMemSet128)
struct Mesh { UINT firstVertex, firstIndex, vertices, indices; };
struct Ship { UINT world, mesh; float lit, s; V3 pos; float m[9]; };
struct Assets
{
    D3DTexture *albedo, *normal, *gloss, *emit; D3DCubeTexture* env[WORLDS]; float sh[WORLDS][12];
    D3DVertexBuffer* vb; D3DIndexBuffer* ib; Mesh mesh[16]; UINT meshes; Ship* ship; UINT ships; UINT bytes;
};

// The start, for tests/start_read.mjs, which reads it from the console's memory: what happened when, in ms since the console was switched on. A file: when, opening, reading, its slowest 256 KB and which one that was, KB
struct Moment { char name[12]; DWORD at, open, read, slowest, which, kb; }; extern "C" volatile LONG jupiterMoments = 0; extern "C" Moment jupiterStart[64] = { 0 };
static Moment* moment(const char* name) { const LONG i = InterlockedIncrement(&jupiterMoments) - 1; static Moment none; if (i >= 64) return &none; Moment& m = jupiterStart[i]; const char* s = strrchr(name, '\\'); strncpy_s(m.name, s ? s + 1 : name, _TRUNCATE); m.at = GetTickCount(); return &m; }
static BYTE* readFile(const char* path, DWORD& size)
{
    Moment& m = *moment(path);
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (f == INVALID_HANDLE_VALUE) die(path);
    size = GetFileSize(f, NULL); BYTE* p = (BYTE*)XPhysicalAlloc(size, MAXULONG_PTR, 0, PAGE_READWRITE); DWORD got = 0;
    if (!p) die(path); m.open = GetTickCount() - m.at; m.kb = size >> 10; const DWORD t = GetTickCount();
    for (DWORD at = 0; at < size; at += got) { const DWORD t0 = GetTickCount(), n = min(size - at, 256u << 10); if (!ReadFile(f, p + at, n, &got, NULL) || got != n) die(path); const DWORD d = GetTickCount() - t0; if (d > m.slowest) { m.slowest = d; m.which = at >> 18; } }
    m.read = GetTickCount() - t; CloseHandle(f); return p;
}

// One allocation holding the base level followed by the mips, tiled level by level (the SDK's SimpleTexture layout).
template <class T> static BYTE* place(T* tex, UINT base, UINT mip, Assets& a)
{
    BYTE* mem = (BYTE*)XPhysicalAlloc(base + mip, MAXULONG_PTR, 4096, PAGE_READWRITE | PAGE_WRITECOMBINE);
    if (!mem) die("texture memory"); a.bytes += base + mip; return mem;
}
static D3DTexture* loadTexture(const BYTE*& src, Assets& a)
{
    const DWORD* h = (const DWORD*)src; const UINT kind = h[0], n = h[1] & 0xffff, levels = h[2], m = h[1] >> 16 ? h[1] >> 16 : n; src += 16;   // header: kind, height << 16 | width (height 0 = square), levels, data bytes
    static const D3DFORMAT fmt[5] = { (D3DFORMAT)MAKESRGBFMT(D3DFMT_DXT1), D3DFMT_DXN, D3DFMT_DXT5A, D3DFMT_DXT5, D3DFMT_DXT1 }; const UINT block = kind == 1 || kind == 3 ? 16 : 8;   // 0 PWL-gamma colour, 1 normals, 2 mask, 3 DXT5 linear, 4 DXT1 linear
    D3DTexture* t = new D3DTexture; UINT base, mip;
    XGSetTextureHeaderEx(n, m, levels, 0, fmt[kind], 0, 0, 0, XGHEADER_CONTIGUOUS_MIP_OFFSET, 0, t, &base, &mip);
    BYTE* mem = place(t, base, mip, a);
    for (UINT l = 0; l < levels; l++)
    {
        const UINT rows = max(1u, (max(1u, m >> l) + 3) / 4), pitch = max(1u, (max(1u, n >> l) + 3) / 4) * block;
        XGTileTextureLevel(n, m, l, XGGetGpuFormat(fmt[kind]), 0, mem + (l ? base : 0) + XGGetMipLevelOffset(t, 0, l), NULL, src, pitch, NULL);
        src += pitch * rows;
    }
    XGOffsetResourceAddress(t, mem); return t;
}
static D3DCubeTexture* loadCube(const BYTE*& src, UINT n, UINT levels, Assets& a)
{
    D3DCubeTexture* t = new D3DCubeTexture; UINT base, mip;
    XGSetCubeTextureHeaderEx(n, levels, 0, D3DFMT_A8R8G8B8, 0, 0, 0, XGHEADER_CONTIGUOUS_MIP_OFFSET, t, &base, &mip);
    BYTE* mem = place(t, base, mip, a);
    for (UINT l = 0; l < levels; l++) for (UINT f = 0; f < 6; f++)
    {
        const UINT s = max(1u, n >> l);
        XGTileTextureLevel(n, n, l, XGGetGpuFormat(D3DFMT_A8R8G8B8), 0, mem + (l ? base : 0) + XGGetMipLevelOffset(t, f, l), NULL, src, s * 4, NULL);
        src += s * s * 4;
    }
    XGOffsetResourceAddress(t, mem); return t;
}

static void loadAssets(Assets& a)
{
    ZeroMemory(&a, sizeof a); DWORD t0 = GetTickCount(); char say[64];
#define LAP(n) { sprintf_s(say, "load " n " %u ms\n", GetTickCount() - t0); OutputDebugStringA(say); t0 = GetTickCount(); }
    DWORD size; BYTE* file; const BYTE* p;
    file = readFile("game:\\media\\hull.bin", size); p = file + 4; LAP("hull file");
    a.albedo = loadTexture(p, a); a.normal = loadTexture(p, a); a.gloss = loadTexture(p, a); a.emit = loadTexture(p, a); XPhysicalFree(file);

    LAP("hull");
    file = readFile("game:\\media\\env.bin", size); { const DWORD* h = (const DWORD*)file; const UINT n = h[1], levels = h[2]; p = file + 16;
        for (int w = 0; w < WORLDS; w++) { memcpy(a.sh[w], p, 48); p += 48; a.env[w] = loadCube(p, n, levels, a); } } XPhysicalFree(file);

    LAP("env");
    file = readFile("game:\\media\\ships.bin", size); { const DWORD* h = (const DWORD*)file; a.meshes = h[0]; if (a.meshes > 16) die("too many meshes"); UINT nv = 0, ni = 0;
        for (UINT i = 0; i < a.meshes; i++) { Mesh& m = a.mesh[i]; m.vertices = h[2 + i * 2]; m.indices = h[3 + i * 2]; m.firstVertex = nv; m.firstIndex = ni; nv += m.vertices; ni += m.indices; }
        CHECK(dev->CreateVertexBuffer(nv * 20, 0, 0, 0, &a.vb, NULL)); CHECK(dev->CreateIndexBuffer(ni * 2, 0, D3DFMT_INDEX16, 0, &a.ib, NULL)); a.bytes += nv * 20 + ni * 2;
        BYTE *v; WORD* ix; CHECK(a.vb->Lock(0, 0, (void**)&v, 0)); CHECK(a.ib->Lock(0, 0, (void**)&ix, 0)); p = file + 8 + a.meshes * 8;
        for (UINT i = 0; i < a.meshes; i++) { const Mesh& m = a.mesh[i]; XMemCpyStreaming_WriteCombined(v + m.firstVertex * 20, p, m.vertices * 20); p += m.vertices * 20; XMemCpyStreaming_WriteCombined(ix + m.firstIndex, p, m.indices * 2); p += (m.indices * 2 + 3) & ~3; }
        a.vb->Unlock(); a.ib->Unlock(); } XPhysicalFree(file);

    LAP("ship meshes");
    file = readFile("game:\\media\\fleet.bin", size); a.ships = *(DWORD*)file; a.ship = new Ship[a.ships]; memcpy(a.ship, file + 4, a.ships * sizeof(Ship)); XPhysicalFree(file);
    if (sizeof(Ship) * a.ships + 4 != size) die("fleet.bin layout");
}

// Vertex data rewritten every frame: lock() once in update(), write sequentially (write-combined: never read back), bind in draw().
template <class T> struct Stream
{
    D3DVertexBuffer* vb[3]; UINT cur, cap;
    void create(UINT count) { cap = count; cur = 0; for (int i = 0; i < 3; i++) CHECK(dev->CreateVertexBuffer(count * sizeof(T), 0, 0, 0, &vb[i], NULL)); }
    T* lock() { cur = (cur + 1) % 3; void* p; vb[cur]->Lock(0, 0, &p, 0); return (T*)p; }
    void unlock() { vb[cur]->Unlock(); }
    void bind(UINT stream) { dev->SetStreamSource(stream, vb[cur], 0, sizeof(T)); }
};
