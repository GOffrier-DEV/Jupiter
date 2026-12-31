// The letters of all text on the screen. The interface's own font (Oxanium, a distance field in hud.bin) has the Latin ones. Every other sign is drawn once from the Noto fonts in media\fonts,
// on a thread of its own, and kept in a texture with room for the 324 signs used last. Until it is there its place stays free; what no font has is an empty box.
#pragma once
#pragma warning(push)
#pragma warning(disable: 4244 4267 4305 4505)
namespace letters { static BYTE* at(const void* p, DWORD n); }
#define STBTT_AT(p, n) letters::at(p, n)
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#pragma warning(pop)
namespace letters
{
// ---- the font files. The one for Chinese, Japanese and Korean has 19 MB: 64 KB are read when they are needed, and given back when nobody asked for a while
enum { PIECE = 65536, KEEP = 48 };
struct File { const char* name; int state; HANDLE h; BYTE* base; DWORD size, count; BYTE* have; DWORD* used; stbtt_fontinfo font; float em; };   // state 0 not opened, 1 good, -1 missing
enum { LATIN, HEBREW, ARABIC, HINDI, THAI, ASIAN, FILES };
static File file[FILES] = { { "NotoSans-Regular.ttf" }, { "NotoSansHebrew-Regular.ttf" }, { "NotoSansArabic-Regular.ttf" }, { "NotoSansDevanagari-Regular.ttf" }, { "NotoSansThai-Regular.ttf" }, { "NotoSansCJK-Regular.ttc" } };
static File* open_; static DWORD touch, pieces; static bool unread; static BYTE nothing[16];
#ifndef FONT_FOLDER
#define FONT_FOLDER "game:\\media\\fonts\\"
#endif
static void giveBack(DWORD keep)                                                         // the pieces nobody used for longest
{
    while (pieces > keep)
    {
        File* f = NULL; DWORD k = 0; for (int i = 0; i < FILES; i++) for (DWORD j = 0; j < file[i].count; j++) if (file[i].have[j] && (!f || file[i].used[j] < f->used[k])) { f = &file[i]; k = j; }
        if (!f) return; VirtualFree(f->base + k * PIECE, PIECE, MEM_DECOMMIT); f->have[k] = 0; pieces--;
    }
}
static BYTE* at(const void* p, DWORD n)                                                  // every read of the font reader comes through here
{
    File& f = *open_; const DWORD_PTR o = (BYTE*)p - f.base; if ((BYTE*)p < f.base || o >= f.size || n > f.size - o) { unread = true; return nothing; }   // a damaged file: zeros instead of a crash
    for (DWORD k = (DWORD)(o / PIECE); k <= (DWORD)((o + n - 1) / PIECE); k++)
    {
        f.used[k] = ++touch; if (f.have[k]) continue; if (pieces >= KEEP) giveBack(KEEP - 2); DWORD got = 0; const DWORD want = min((DWORD)PIECE, f.size - k * PIECE);
        if (!VirtualAlloc(f.base + k * PIECE, PIECE, MEM_COMMIT, PAGE_READWRITE)) { unread = true; return nothing; } pieces++; f.have[k] = 1;
        if (SetFilePointer(f.h, k * PIECE, NULL, FILE_BEGIN) != k * PIECE || !ReadFile(f.h, f.base + k * PIECE, want, &got, NULL) || got != want) { VirtualFree(f.base + k * PIECE, PIECE, MEM_DECOMMIT); f.have[k] = 0; pieces--; unread = true; return nothing; }
    }
    return (BYTE*)p;
}
static bool ready(File& f)
{
    open_ = &f; if (f.state) return f.state > 0; f.state = -1; char p[128]; sprintf_s(p, FONT_FOLDER "%s", f.name); f.h = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f.h == INVALID_HANDLE_VALUE) { sys::logf("letters: %s is missing\n", f.name); return false; }
    f.size = GetFileSize(f.h, NULL); f.count = f.size < 1024 || f.size > 64 << 20 ? 0 : (f.size + PIECE - 1) / PIECE; if (f.count) { f.have = (BYTE*)calloc(f.count, 1); f.used = (DWORD*)calloc(f.count, 4); f.base = (BYTE*)VirtualAlloc(NULL, f.count * PIECE, MEM_RESERVE, PAGE_READWRITE); }
    unread = false; const bool ok = f.count && f.have && f.used && f.base && stbtt_InitFont(&f.font, f.base, stbtt_GetFontOffsetForIndex(f.base, 0)) && !unread;
    if (!ok) { sys::logf("letters: %s cannot be used\n", f.name); if (f.base) { for (DWORD k = 0; k < f.count; k++) if (f.have && f.have[k]) pieces--; VirtualFree(f.base, 0, MEM_RELEASE); } free(f.have); free(f.used); f.have = NULL; f.used = NULL; f.base = NULL; f.count = 0; CloseHandle(f.h); return false; }
    f.em = stbtt_ScaleForMappingEmToPixels(&f.font, 1); f.state = 1; return true;
}
static File* fileFor(UINT c, int& glyph)                                                 // the font that has a sign; Chinese signs come in their Japanese shape, the file's first
{
    const int own = c >= 0x590 && c < 0x600 || c >= 0xFB1D && c < 0xFB50 ? HEBREW : c >= 0x600 && c < 0x780 || c >= 0xFB50 && c < 0xFE00 || c >= 0xFE70 && c < 0xFEFF ? ARABIC : c >= 0x900 && c < 0x980 ? HINDI : c >= 0xE00 && c < 0xE80 ? THAI : c >= 0x2E80 ? ASIAN : LATIN, order[3] = { own, LATIN, ASIAN };
    for (int i = 0; i < 3; i++) if ((!i || order[i] != own) && ready(file[order[i]])) { glyph = stbtt_FindGlyphIndex(&file[order[i]].font, (int)c); if (glyph && !unread) return &file[order[i]]; } return NULL;
}

// ---- one sign as a distance field, 56 x 56 texels: 128 is the edge, as in hud.bin
enum { SIDE = 56, EM = 42, SPREAD = 7, FINE = SIDE * 2, ACROSS = 18, SIGNS = ACROSS * ACROSS, TEXTURE = 1024 };
struct Sign { WORD w, h; float left, top, adv, em; };                                    // left, top, adv in em; em = texels to the em, less than EM for a sign that is too large
static float grid[2][FINE * FINE]; static BYTE ink[FINE * FINE];
static void apart(float* f, int step, int n)                                             // squared distance to the nearest point, one line (Felzenszwalb and Huttenlocher)
{
    static float g[FINE], z[FINE + 1]; static int v[FINE]; int k = 0; for (int i = 0; i < n; i++) g[i] = f[i * step]; v[0] = 0; z[0] = -1e20f; z[1] = 1e20f;
    for (int q = 1; q < n; q++) { float s; for (;;) { const int r = v[k]; s = (g[q] - g[r] + (float)(q * q - r * r)) / (2 * (q - r)); if (s > z[k] || !k) break; k--; } if (s <= z[k]) s = z[k]; v[++k] = q; z[k] = s; z[k + 1] = 1e20f; }
    for (int q = 0, i = 0; q < n; q++) { while (z[i + 1] < q) i++; const float d = (float)(q - v[i]); f[q * step] = d * d + g[v[i]]; }
}
static void field(BYTE* to)                                                              // ink = how much of each fine pixel is covered
{
    for (int i = 0; i < FINE * FINE; i++) { const float a = ink[i] / 255.0f, d = .5f - a; grid[0][i] = a >= 1 ? 0 : a <= 0 ? 1e9f : d > 0 ? d * d : 0; grid[1][i] = a >= 1 ? 1e9f : a <= 0 ? 0 : d < 0 ? d * d : 0; }
    for (int k = 0; k < 2; k++) { for (int x = 0; x < FINE; x++) apart(grid[k] + x, FINE, FINE); for (int y = 0; y < FINE; y++) apart(grid[k] + y * FINE, 1, FINE); }
    for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) { float d = 0; for (int k = 0; k < 4; k++) { const int i = (y * 2 + (k >> 1)) * FINE + x * 2 + (k & 1); d += sqrtf(grid[1][i]) - sqrtf(grid[0][i]); } to[y * SIDE + x] = (BYTE)max(0.0f, min(255.0f, 127.5f + d * (127.5f / (8 * SPREAD)) + .5f)); }   // d = four distances in half texels
}
static bool make(UINT c, Sign& s, BYTE* to)                                              // false: no font has it, a box instead. s.w = 0: nothing to see, a space
{
    int g = 0; unread = false; ZeroMemory(&s, sizeof s); s.em = EM; ZeroMemory(ink, sizeof ink); const int pad = SPREAD * 2; File* const f = fileFor(c, g);
    if (f)
    {
        int adv = 0, bear = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0; stbtt_GetGlyphHMetrics(&f->font, g, &adv, &bear); float scale = f->em * EM * 2; stbtt_GetGlyphBitmapBox(&f->font, g, scale, scale, &x0, &y0, &x1, &y1);
        if (const int most = max(x1 - x0, y1 - y0)) if (most > FINE - 2 * pad) { const float k = (FINE - 2 * pad - 2) / (float)most; s.em = EM * k; scale *= k; stbtt_GetGlyphBitmapBox(&f->font, g, scale, scale, &x0, &y0, &x1, &y1); }
        const int w = x1 - x0, h = y1 - y0; s.adv = adv * f->em; if (!unread && (w <= 0 || h <= 0)) return true;
        if (!unread && w <= FINE - 2 * pad && h <= FINE - 2 * pad) { stbtt_MakeGlyphBitmap(&f->font, ink + pad * FINE + pad, w, h, FINE, scale, scale, g); if (!unread) { s.w = (WORD)((w + 2 * pad + 1) / 2); s.h = (WORD)((h + 2 * pad + 1) / 2); s.left = (x0 - pad) / (2 * s.em); s.top = (y0 - pad) / (2 * s.em); field(to); return true; } }
        ZeroMemory(ink, sizeof ink); s.em = EM;
    }
    const int w = 44, h = 60, t = 6; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (x < t || y < t || x >= w - t || y >= h - t) ink[(y + pad) * FINE + x + pad] = 255;
    s.w = (w + 2 * pad) / 2; s.h = (h + 2 * pad) / 2; s.left = (8 - pad) / (2.0f * EM); s.top = (-h - pad) / (2.0f * EM); s.adv = (w + 16) / (2.0f * EM); field(to); return false;
}

// ---- the signs in the texture. The drawing thread gives out places and looks signs up, the thread below makes them; "state" says whose turn it is
enum { FREE, WANTED, MAKING, MADE, READY }; struct Place { volatile LONG state; UINT c, seen; short next; bool missing; int mail; Sign s; }; static Place place_[SIGNS]; static short chain[256]; static UINT now_;
struct Mail { volatile LONG full; BYTE px[SIDE * SIDE]; }; static Mail mail[8]; static HANDLE bell; static D3DTexture* signs;
static Place* find(UINT c)                                                               // drawing thread; NULL: no place for it now
{
    for (int i = chain[c & 255]; i; i = place_[i - 1].next) if (place_[i - 1].c == c) { place_[i - 1].seen = now_; return &place_[i - 1]; }
    int best = -1; for (int i = 0; i < SIGNS; i++) { const Place& p = place_[i]; if (p.state == FREE) { best = i; break; } if ((p.state == READY || p.state == WANTED) && now_ - p.seen > 5 && (best < 0 || p.seen < place_[best].seen)) best = i; } if (best < 0) return NULL;
    Place& p = place_[best]; const LONG was = p.state; if (was == READY) p.state = FREE; else if (was == WANTED && InterlockedCompareExchange(&p.state, FREE, WANTED) != WANTED) return NULL;
    if (was != FREE) for (short* k = &chain[p.c & 255]; *k; k = &place_[*k - 1].next) if (*k == best + 1) { *k = p.next; break; }
    p.c = c; p.seen = now_; p.missing = false; p.next = chain[c & 255]; chain[c & 255] = (short)(best + 1); __lwsync(); p.state = WANTED; SetEvent(bell); return &p;
}
static void step()                                                                       // drawing thread, once a frame: takes over what is finished
{
    now_++; if (!signs) return; D3DLOCKED_RECT r; r.pBits = NULL;
    for (int i = 0; i < SIGNS; i++)
    {
        Place& p = place_[i]; if (p.state != MADE) continue; __lwsync(); if (p.s.w)
        {
            if (!r.pBits && FAILED(signs->LockRect(0, &r, NULL, D3DLOCK_NOOVERWRITE))) return; Mail& m = mail[p.mail]; for (int y = 0; y < SIDE; y++) memcpy((BYTE*)r.pBits + (i / ACROSS * SIDE + y) * r.Pitch + i % ACROSS * SIDE, m.px + y * SIDE, SIDE); __lwsync(); m.full = 0;
        }
        p.state = READY; SetEvent(bell);
    }
    if (r.pBits) signs->UnlockRect(0);
}
static bool makeOne()                                                                    // false: nothing to do, or no free letter box
{
    int b = 0; while (b < 8 && mail[b].full) b++; if (b == 8) return false; int best = -1; for (int i = 0; i < SIGNS; i++) if (place_[i].state == WANTED && (best < 0 || (int)(place_[i].seen - place_[best].seen) > 0)) best = i;   // what is on the screen now goes first
    if (best < 0) return false; Place& p = place_[best]; if (InterlockedCompareExchange(&p.state, MAKING, WANTED) != WANTED) return true; __lwsync(); Sign s; const bool ok = make(p.c, s, mail[b].px);
    if (!ok) { static UINT told[32]; static int n; bool known = n == 32; for (int i = 0; i < n; i++) known = known || told[i] == p.c; if (!known) { told[n++] = p.c; sys::logf("letters: no font has U+%04X\n", p.c); } }
    p.s = s; p.missing = !ok; p.mail = b; if (s.w) mail[b].full = 1; __lwsync(); p.state = MADE; return true;
}
static DWORD WINAPI maker(void*)
{
    for (DWORD last = 0;;) { if (WaitForSingleObject(bell, 1000) == WAIT_TIMEOUT) { if (pieces && GetTickCount() - last > 5000) giveBack(0); continue; } while (makeOne()) last = GetTickCount(); }
}

// ---- the interface's own font
enum { CHARS = 224, FACES = 2, RING = CHARS * FACES, SOLID, CELLS }; enum { MEDIUM, SEMI };
struct Glyph { WORD x, y, w, h; float left, top, adv; };
static Glyph glyph[CELLS]; static signed char kern[FACES][CHARS][CHARS]; static float atlasW, atlasH, atlasEm, atlasSpread; static D3DTexture* atlas;
#ifndef LETTERS_TEST
#ifdef TEST_ALT_HUD                                                                     // a test build next to an installed Jupiter whose hud.bin has another layout
#define HUD_BIN "game:\\media\\hud_m.bin"
#elif defined TEST_FAKE && !defined TEST_FILM_MEMORY                                    // the new atlas under a name of its own: other builds on the console still read the old one
#define HUD_BIN "game:\\media\\hud_t.bin"
#else
#define HUD_BIN "game:\\media\\hud.bin"
#endif
static void load()                                                                       // once, before hud and media
{
    DWORD size; BYTE* f = readFile(HUD_BIN, size); const DWORD* h = (const DWORD*)f; const UINT w = h[1], n = h[2]; if (h[0] != 0x48554431 || h[3] != CHARS || size != 24 + sizeof glyph + sizeof kern + w * n) die("hud.bin layout");
    atlasW = (float)w; atlasH = (float)n; atlasEm = (float)h[4]; atlasSpread = (float)h[5]; const BYTE* p = f + 24; memcpy(glyph, p, sizeof glyph); p += sizeof glyph; memcpy(kern, p, sizeof kern); p += sizeof kern;
    atlas = new D3DTexture; UINT base, mip; XGSetTextureHeaderEx(w, n, 1, 0, D3DFMT_L8, 0, 0, 0, XGHEADER_CONTIGUOUS_MIP_OFFSET, 0, atlas, &base, &mip); BYTE* mem = place(atlas, base, mip, assets); XGTileTextureLevel(w, n, 0, XGGetGpuFormat(D3DFMT_L8), 0, mem, NULL, p, w, NULL); XGOffsetResourceAddress(atlas, mem); XPhysicalFree(f);
    CHECK(dev->CreateTexture(TEXTURE, TEXTURE, 1, 0, D3DFMT_LIN_L8, 0, &signs, NULL)); bell = CreateEvent(NULL, FALSE, FALSE, NULL); HANDLE t = CreateThread(NULL, 128 * 1024, maker, NULL, CREATE_SUSPENDED, NULL); XSetThreadProcessor(t, 3); SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); ResumeThread(t); CloseHandle(t);
}
struct Font { Glyph glyph[CELLS]; signed char kern[FACES][CHARS][CHARS]; float w, h, em, spread; D3DTexture* atlas; }; static Font* other; static bool worn;   // a second font, for another look (blades.h): lies ready, and wear() trades it with the one in use
static bool bring(const char* path)
{
    if (other) return true; DWORD size; BYTE* f = readFile(path, size); const DWORD* h = (const DWORD*)f; const UINT w = h[1], n = h[2]; Font* o = new Font; if (size < 24 || h[0] != 0x48554431 || h[3] != CHARS || size != 24 + sizeof o->glyph + sizeof o->kern + w * n) { XPhysicalFree(f); delete o; return false; }
    o->w = (float)w; o->h = (float)n; o->em = (float)h[4]; o->spread = (float)h[5]; const BYTE* p = f + 24; memcpy(o->glyph, p, sizeof o->glyph); p += sizeof o->glyph; memcpy(o->kern, p, sizeof o->kern); p += sizeof o->kern;
    o->atlas = new D3DTexture; UINT base, mip; XGSetTextureHeaderEx(w, n, 1, 0, D3DFMT_L8, 0, 0, 0, XGHEADER_CONTIGUOUS_MIP_OFFSET, 0, o->atlas, &base, &mip); BYTE* mem = place(o->atlas, base, mip, assets); XGTileTextureLevel(w, n, 0, XGGetGpuFormat(D3DFMT_L8), 0, mem, NULL, p, w, NULL); XGOffsetResourceAddress(o->atlas, mem); XPhysicalFree(f); other = o; return true;
}
static void wear(bool second)                                                            // drawing thread, before anything is laid out
{
    if (!other || second == worn) return; worn = second; static Font t; memcpy(t.glyph, glyph, sizeof glyph); memcpy(t.kern, kern, sizeof kern); t.w = atlasW; t.h = atlasH; t.em = atlasEm; t.spread = atlasSpread; t.atlas = atlas;
    memcpy(glyph, other->glyph, sizeof glyph); memcpy(kern, other->kern, sizeof kern); atlasW = other->w; atlasH = other->h; atlasEm = other->em; atlasSpread = other->spread; atlas = other->atlas; *other = t;
}
static void bind(int i, D3DTexture* t)                                                   // a texture of letters, for the shaders of hud and media
{
    dev->SetTexture(i, t); dev->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_NONE); dev->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
}
#endif

// ---- a line of text: where every letter goes. Everything in em, from the start of the line; y downwards from the base line
struct Spot { float x, y, w, h, u0, v0, u1, v1, gain; };                                 // u0 above 1.5: in the texture of signs, 2 to the right. gain: how sharp the edge is, for one pixel to the em
enum { LINE = 300 }; static Spot spot[LINE];
static float pixels;                                                                     // above 0: every letter takes whole pixels, as the old dashboard sets text; the number of pixels to the em. Set only around calls of that look
static float step(float adv) { return pixels > 0 ? ceilf(adv * pixels - .02f) / pixels : adv; }
static int own1(UINT c) { const BYTE b = own(c); return !b ? -1 : b < 32 ? '?' - 32 : b - 32; }
static float lay(int face, const char* t, int& n, Spot* o = spot)                        // the width; n letters in o. Drawing thread only
{
    static UINT c[LINE]; const int k = order(t, c, LINE); float pen = 0; int before = -1; n = 0;
    for (int i = 0; i < k; i++)
    {
        const int a = own1(c[i]); Spot& s = o[n];
        if (a >= 0)
        {
            const Glyph& g = glyph[face * CHARS + a]; if (before >= 0) pen += kern[face][before][a] / 512.0f; before = a;
            if (g.w) { s.x = pen + g.left; s.y = g.top; s.w = g.w / atlasEm; s.h = g.h / atlasEm; s.u0 = g.x / atlasW; s.v0 = g.y / atlasH; s.u1 = (g.x + g.w) / atlasW; s.v1 = (g.y + g.h) / atlasH; s.gain = 2 * atlasSpread / atlasEm; n++; } pen += step(g.adv); continue;
        }
        before = -1; const Place* p = find(c[i]); if (!p || p->state != READY) { pen += c[i] >= 0x2E80 && c[i] < 0xFB00 ? 1 : .55f; continue; } const Sign& q = p->s; const int at = (int)(p - place_);
        if (q.w) { const float u = (float)(at % ACROSS * SIDE), v = (float)(at / ACROSS * SIDE); s.x = pen + q.left; s.y = q.top; s.w = q.w / q.em; s.h = q.h / q.em; s.u0 = 2 + u / TEXTURE; s.v0 = v / TEXTURE; s.u1 = 2 + (u + q.w) / TEXTURE; s.v1 = (v + q.h) / TEXTURE; s.gain = 2 * SPREAD / q.em; n++; } pen += q.adv;
    }
    return pen;
}
static float width(int face, float size, const char* t) { int n; return lay(face, t, n) * size; }
static int fitting(int face, float size, const char* t, float room)                      // how many bytes fit, whole characters only
{
    float w = 0; int before = -1; const char *s = t, *good = t; while (const UINT c = next(s))
    {
        const int a = own1(c); if (a >= 0) { w += step(glyph[face * CHARS + a].adv) + (before >= 0 ? kern[face][before][a] / 512.0f : 0); before = a; } else { before = -1; if (!dropped(c)) { const Place* p = find(c); w += p && p->state == READY ? p->s.adv : c >= 0x2E80 && c < 0xFB00 ? 1 : .55f; } } if (w * size > room) break; good = s;
    }
    return (int)(good - t);
}
static const char* shortened(int face, float size, const char* t, float room, char* s, int cap)   // cut with an ellipsis if it is too long
{
    if (width(face, size, t) <= room && (int)strlen(t) < cap) { strcpy_s(s, cap, t); return s; } int n = fit(t, min(fitting(face, size, t, room - width(face, size, "\x85")), cap - 4)); while (n && t[n - 1] == ' ') n--; memcpy(s, t, n); dots(s, n, cap); return s;
}
}
