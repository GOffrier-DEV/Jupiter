// Another look: the blades of the console's own dashboard from before 2008, played from the original drawings, movements, letters and sounds. What the pages hold and what the buttons do stays with shell.h and hud.h.
// The files are made by tools/blades.mjs from the user's own copy of the old system and are never part of Jupiter. Places and sizes in here are those of the original pages, on its canvas of 1120 x 770.
#pragma once
#include "blades_vs.h"
#include "blades_ps.h"
extern "C" void WINAPI HalOpenCloseODDTray(DWORD open);                                  // the old dashboard passes 1 while the tray is shut or closing (states 0 and 1) and 0 while it is out or opening (2 and 3)
namespace blades
{
enum { FOCUS, SELECT, BACK, SWITCH, THIRD = SWITCH + 4, OPENED, CLOSED, NOTHING, CUES }; static UINT cues; static struct Sound { const BYTE* at; DWORD bytes; } sound[CUES]; static void cue(int c) { cues |= 1u << c; }
// How loud, in decibels, out of the old dashboard's pages (dashmain.xui); -12 is what a sound has without a word about it, like all buttons. Changing blades plays the same sound twice at once, at -32 and at -30
static float loudness(int c) { return c >= SWITCH && c < THIRD ? powf(10, -32 / 20.0f) + powf(10, -30 / 20.0f) : powf(10, (c == THIRD ? -28 : c == OPENED || c == CLOSED ? -22 : -12) / 20.0f); }
   // the order in tools/blades.mjs
struct Node                                                                              // one object of the original pages; written by tools/blades.mjs, all big-endian
{
    int kid, kids, visual, shape, fill, blend, anchor, show, tag, own, ramp, stop, stops, track, tracks, kind, data, text, icon, style, shadow;   // kind 1 text, 2 picture. data: which text or picture of the control it shows, unless it has its own
    float size, gap, end, w, h, op, pos[3], scale[3], rot[4], piv[3], color[4], ft[2], fs[2], fr, nat[2];
};
struct Track { int id, key, n; }; struct Key { float f; int i; float in, out, es, v[4]; }; struct Stop { float c[4], p; }; struct Shape { int v, n, i, c; };
struct Control { char name[32]; int node, at, n; }; struct State { char name[24]; float from, to, next; int loop; }; struct Icon { char name[32]; float x, y, w, h; };
enum { SHOW, OPACITY, POSITION, SCALE, ROTATION, PIVOT, WIDTH, HEIGHT, VISUAL, FILL_SCALE, FILL_ROTATION, FILL_MOVE, COLOR, PICTURE, STOP_COLOR = 16, STOP_PLACE = 32, HEAD = 19, RAMP = 256, LIVELY = 64, ITEMS = 1500, SOFT_W = 640, SOFT_H = 360 };
static const int* head; static const Node* node; static const Track* track; static const Key* key; static const Stop* stop_; static const Shape* shape_; static const Control* control_; static const State* state_; static const Icon* icon_; static const char* text_;
enum { SHEET_H = 640 };                                                                  // the sheet of our own pictures is 512 wide
static D3DVertexBuffer* vb; static D3DIndexBuffer* ib; static D3DVertexDeclaration* decl; static D3DVertexShader* vs; static D3DPixelShader* ps; static D3DTexture *ramps, *sheet, *lively[3], *soft; static D3DSurface* softRT; static int softEnd;   // soft: the colours far behind, see softly()
static int looks;                                                                        // 0 not read yet, 1 there, -1 cannot be used
static bool on() { return hud::skin != NULL; }
using shell::Page; using shell::Row;

static bool bring()
{
    if (looks) return looks > 0; looks = -1; if (!tab_system::skins()) return false; const DWORD t0 = GetTickCount(); DWORD size; const BYTE* f = readFile(BLADES_BIN, size); head = (const int*)f; if (size < HEAD * 4 || head[0] != 0x424C4435 || head[12] != 512 || head[14] != CUES || !letters::bring(BLADES_FONT)) { sys::logf("blades: files of another version\n"); return false; }
    const BYTE* p = f + HEAD * 4;
    #define LIST(to, type, n) to = (const type*)p; p += (n) * sizeof(type)
    const float* v; const WORD* ix; LIST(node, Node, head[4]); LIST(track, Track, head[5]); LIST(key, Key, head[6]); LIST(stop_, Stop, head[7]); LIST(shape_, Shape, head[8]); v = (const float*)p; p += head[9] * 28; LIST(ix, WORD, head[10]); LIST(control_, Control, head[16]); LIST(state_, State, head[17]); LIST(icon_, Icon, head[13]); LIST(text_, char, head[18]);
    #undef LIST
    const DWORD *ramp = (const DWORD*)p, *px = ramp + head[11] * RAMP; const int* bytes = (const int*)(px + 512 * SHEET_H); p = (const BYTE*)(bytes + CUES); for (int i = 0; i < CUES; i++) { sound[i].at = p; sound[i].bytes = bytes[i]; p += bytes[i]; } if (p != f + size) { sys::logf("blades: file has a wrong size\n"); return false; }
    void* to; CHECK(dev->CreateVertexBuffer(head[9] * 28, 0, 0, 0, &vb, NULL)); CHECK(vb->Lock(0, 0, &to, 0)); memcpy(to, v, head[9] * 28); vb->Unlock(); CHECK(dev->CreateIndexBuffer(head[10] * 2, 0, D3DFMT_INDEX16, 0, &ib, NULL)); CHECK(ib->Lock(0, 0, &to, 0)); memcpy(to, ix, head[10] * 2); ib->Unlock();
    D3DLOCKED_RECT r; CHECK(dev->CreateTexture(RAMP, head[11], 1, 0, D3DFMT_LIN_A8R8G8B8, 0, &ramps, NULL)); ramps->LockRect(0, &r, NULL, 0); for (int y = 0; y < head[11]; y++) memcpy((BYTE*)r.pBits + y * r.Pitch, ramp + y * RAMP, RAMP * 4); ramps->UnlockRect(0);
    CHECK(dev->CreateTexture(512, SHEET_H, 1, 0, D3DFMT_LIN_A8R8G8B8, 0, &sheet, NULL)); sheet->LockRect(0, &r, NULL, 0); for (int y = 0; y < SHEET_H; y++) memcpy((BYTE*)r.pBits + y * r.Pitch, px + y * 512, 2048); sheet->UnlockRect(0);
    { D3DSURFACE_PARAMETERS q; ZeroMemory(&q, sizeof q); CHECK(dev->CreateRenderTarget(SOFT_W, SOFT_H, D3DFMT_A2B10G10R10, D3DMULTISAMPLE_NONE, 0, FALSE, &softRT, &q)); CHECK(dev->CreateTexture(SOFT_W, SOFT_H, 1, 0, D3DFMT_A2B10G10R10, 0, &soft, NULL)); }
    for (int i = 0; i < 3; i++) CHECK(dev->CreateTexture(RAMP, LIVELY, 1, 0, D3DFMT_LIN_A8R8G8B8, 0, &lively[i], NULL));
    const D3DVERTEXELEMENT9 e[] = { { 0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 }, { 0, 24, D3DDECLTYPE_FLOAT1, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1 }, D3DDECL_END() };
    CHECK(dev->CreateVertexDeclaration(e, &decl)); CHECK(dev->CreateVertexShader(g_blades_vs, &vs)); CHECK(dev->CreatePixelShader(g_blades_ps, &ps)); looks = 1; sys::logf("blades: %d objects, %u ms\n", head[4], GetTickCount() - t0); return true;
}

// ---- where things are: points are rows, four of them; the last column is always 0 0 0 1
struct Mx { float m[4][3]; };
static Mx operator*(const Mx& a, const Mx& b) { Mx r; for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) r.m[i][k] = a.m[i][0] * b.m[0][k] + a.m[i][1] * b.m[1][k] + a.m[i][2] * b.m[2][k] + (i == 3 ? b.m[3][k] : 0); return r; }
static const Mx kNone = { { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 0 } } };
static Mx moved(float x, float y, const Mx& m) { Mx r = m; for (int k = 0; k < 3; k++) r.m[3][k] += x * m.m[0][k] + y * m.m[1][k]; return r; }
static Mx local(const float* pos, const float* s, const float* q, const float* p)       // around the pivot: size, then turn; then to its place
{
    const float l = 1 / max(1e-6f, sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3])), X = q[0] * l, Y = q[1] * l, Z = q[2] * l, W_ = q[3] * l;
    Mx r = { { { s[0] * (1 - 2 * (Y * Y + Z * Z)), s[0] * 2 * (X * Y + Z * W_), s[0] * 2 * (X * Z - Y * W_) }, { s[1] * 2 * (X * Y - Z * W_), s[1] * (1 - 2 * (X * X + Z * Z)), s[1] * 2 * (Y * Z + X * W_) }, { s[2] * 2 * (X * Z + Y * W_), s[2] * 2 * (Y * Z - X * W_), s[2] * (1 - 2 * (X * X + Y * Y)) } } };
    for (int k = 0; k < 3; k++) r.m[3][k] = p[k] + pos[k] - p[0] * r.m[0][k] - p[1] * r.m[1][k] - p[2] * r.m[2][k]; return r;
}
struct View { float sx, sy, ty; }; static const View kDash = { 1280 / 1120.0f, 720 / 660.0f, -64 }, kHud = { 720 / 770.0f, 720 / 770.0f, 0 }; static View view = kDash;   // canvas to 1280 x 720: the dashboard fills the width, the Guide keeps its proportions
struct Seen { float x[3], y[3], w[3]; };                                                 // a point of a flat object to the screen; distance = 1 + depth / 1000, the division comes last
static Seen seen(const Mx& m) { Seen g; for (int i = 0; i < 3; i++) { const float* r = m.m[i == 2 ? 3 : i]; g.x[i] = r[0] * view.sx; g.y[i] = r[1] * view.sy; g.w[i] = r[2] * .001f; } g.y[2] += view.ty; g.w[2] += 1; return g; }
static hud::P2 at(const Seen& g, float x, float y) { const float w = 1 / max(.02f, g.w[0] * x + g.w[1] * y + g.w[2]); const hud::P2 p = { (g.x[0] * x + g.x[1] * y + g.x[2]) * w, (g.y[0] * x + g.y[1] * y + g.y[2]) * w }; return p; }

// ---- what gets drawn, in order: shapes one by one, letters and pictures in runs of hud.h's vertices
struct Item { int shape, blend, sheet; UINT first; D3DTexture* ramp; float v[24], p[8]; };   // shape -1: a run that starts at vertex "first"; sheet 0 letters only, 1 pictures of hud.h, 2 our own, 3 the background, 4 to 8 see draw(), 9 to 12 the pictures of a theme
static Item item[ITEMS]; static int items; static BYTE* livelyAt; static int livelyPitch, livelyRows, livelyNow;
static bool run(int which)                                                               // before letters or pictures are added
{
    Item* i = items ? &item[items - 1] : NULL; if (i && i->shape < 0 && i->sheet < 3 && (!which || !i->sheet || i->sheet == which)) { if (which) i->sheet = which; return true; } if (items >= ITEMS) return false; i = &item[items++]; i->shape = -1; i->sheet = which; i->first = hud::used; return true;
}
static void patch(const Seen& g, float x, float y, float w, float h, float u0, float v0, float u1, float v1, DWORD c, float gain, float bias, float push = 0)
{
    if (!hud::room()) return; const hud::P2 a = at(g, x, y), b = at(g, x + w, y), d = at(g, x + w, y + h), e = at(g, x, y + h); hud::put(a.x + push, a.y + push, u0, v0, c, gain, bias); hud::put(b.x + push, b.y + push, u1, v0, c, gain, bias); hud::put(d.x + push, d.y + push, u1, v1, c, gain, bias); hud::put(e.x + push, e.y + push, u0, v1, c, gain, bias);
}
static DWORD tone(const float* c, float op) { return hud::shade((DWORD)(sat(c[0]) * 255 + .5f) << 16 | (DWORD)(sat(c[1]) * 255 + .5f) << 8 | (DWORD)(sat(c[2]) * 255 + .5f), c[3] * op); }
enum { SHADOW = 1, ONE_LINE = 0x30, RIGHT = 0x200, CENTER = 0x400, MIDDLE = 0x1000 };
static void words(const Seen& g, float w, float h, const char* t, float points, float gap, int style, const float* color, float op, DWORD shadow)
{
    if (!t || !*t || op < .004f || !run(0)) return; const float em = points * 4 / 3, k0 = 1 / max(.05f, g.w[2]), across = sqrtf(g.x[0] * g.x[0] + g.y[0] * g.y[0]) * k0, down = sqrtf(g.x[1] * g.x[1] + g.y[1] * g.y[1]) * k0, fine = sqrtf(fabsf(g.x[0] * g.y[1] - g.x[1] * g.y[0])) * k0; static hud::Lines l;
    if (across < .01f || down < .01f) return; const float rise = ceilf(1.0132f * em * down) / down, line = rise + ceilf(.2002f * em * down) / down + gap * 4 / 3; letters::pixels = em * across;   // rows and letters start on whole pixels of 1280 x 720
    if (style & ONE_LINE) { l.n = 1; letters::shortened(0, em, t, w + 1, l.s[0], sizeof l.s[0]); } else hud::wrap(l, 0, em, t, w, max(1, min(10, (int)(h / line + .15f)))); const float top = style & MIDDLE ? (h - line * l.n) * .5f : 0;
    for (int i = 0; i < l.n; i++)
    {
        int n; const float all = letters::lay(0, l.s[i], n) * em, x = style & RIGHT ? w - all : style & CENTER ? (w - all) * .5f : 0, y = top + rise + i * line;
        for (int pass = style & SHADOW ? 0 : 1; pass < 2; pass++) { const DWORD c = pass ? tone(color, op) : hud::shade(shadow & 0xffffff, (shadow >> 24) / 255.0f * op); for (int k = 0; k < n; k++) { const letters::Spot& q = letters::spot[k]; patch(g, x + q.x * em, y + q.y * em, q.w * em, q.h * em, q.u0, q.v0, q.u1, q.v1, c, q.gain * em * fine, .5f, pass ? 0 : 1.0f); } }
    }
    letters::pixels = 0;
}
static int icon(const char* name) { for (int i = 0; i < head[13]; i++) if (!strcmp(icon_[i].name, name)) return i; return -1; }
static void picture(const Seen& g, float x, float y, float w, float h, int which, short code, float op)   // code: a picture of a row; until it is there, or without one, our own picture "which"
{
    if (op < .004f) return; float shown = 0; const hud::PicturePlace* p = code >= 0 ? hud::findPlace(code) : NULL; const float n = 1.0f / 512, nv = 1.0f / SHEET_H, e = .5f;
    if (p) { hud::PicturePlace& q = hud::place_[p - hud::place_]; q.last = hud::tick; shown = q.a = min(1.0f, q.a + q.gain); q.gain = 0; } else if (code >= 0 && hud::wanted < 0) hud::wanted = code;
    if (shown < 1 && which >= 0 && run(2)) { const Icon& i = icon_[which]; patch(g, x, y, w, h, i.x * n, i.y * nv, (i.x + i.w) * n, (i.y + i.h) * nv, hud::shade(0xffffff, op * (1 - shown)), 0, 2); }
    if (shown > 0 && run(1)) { const int k = (int)(p - hud::place_); const float u = (float)(k % 8 * 64), v = (float)(k / 8 * 64); patch(g, x, y, w, h, (u + e) * n, (v + e) * n, (u + 64 - e) * n, (v + 64 - e) * n, hud::shade(0xffffff, op * shown), 0, 2); }
}
static void sheetOver(DWORD rgb, float a) { if (a < .004f || !run(0)) return; const hud::P2 q[4] = { { 0, 0 }, { W, 0 }, { W, H }, { 0, H } }; const DWORD c = hud::shade(rgb, a); hud::flat(q[0], q[1], q[2], q[3], c, c, c, c); }   // the whole screen in one colour

// ---- the original's movements. 60 frames a second
static float bend(float t, float in, float out, float es)                                // slow start and end: a curve with two handles
{
    const float s = es / 100, x1 = s, y1 = s * (1 - out / 100), x2 = 1 - s, y2 = 1 - s * (1 - in / 100); float lo = 0, hi = 1; for (int i = 0; i < 16; i++) { const float m = (lo + hi) * .5f, u = 1 - m; if (3 * m * u * u * x1 + 3 * m * m * u * x2 + m * m * m < t) lo = m; else hi = m; } const float m = lo, u = 1 - m; return 3 * m * u * u * y1 + 3 * m * m * u * y2 + m * m * m;
}
static void value(const Track& t, float f, float* v)
{
    const Key* k = key + t.key; int lo = 0, hi = t.n - 1; while (lo < hi) { const int m = (lo + hi + 1) / 2; if (k[m].f <= f) lo = m; else hi = m - 1; } const Key& a = k[lo]; for (int i = 0; i < 4; i++) v[i] = a.v[i]; if (lo + 1 >= t.n || f <= a.f || a.i == 1) return;
    const Key& b = k[lo + 1]; float u = (f - a.f) / (b.f - a.f); if (a.i == 2) u = bend(u, a.in, a.out, a.es); float g = 1; if (t.id == ROTATION && a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2] + a.v[3] * b.v[3] < 0) g = -1; for (int i = 0; i < 4; i++) v[i] = t.id == ROTATION ? a.v[i] * (1 - u) + g * b.v[i] * u : a.v[i] + (b.v[i] - a.v[i]) * u;
}
static int gradient(const Stop* s, int n)                                                // one that changes: a row of its own for this frame. -1: no room
{
    if (!livelyAt || livelyRows >= LIVELY) return -1; DWORD* o = (DWORD*)(livelyAt + livelyRows * livelyPitch); int a = 0, b = 1; float c[4];
    for (int i = 0; i < RAMP; i++)
    {
        const float u = i / 256.0f; float t = 1; if (u > s[b].p) { a = b; if (b + 1 < n) b++; } if (a != b && s[b].p - s[a].p >= 1e-4f) t = u >= s[a].p ? (u - s[a].p) / (s[b].p - s[a].p) : 0; for (int k = 0; k < 4; k++) c[k] = sat(s[a].c[k] + (s[b].c[k] - s[a].c[k]) * t) * 255 + .5f;
        *o++ = (DWORD)c[3] << 24 | (DWORD)c[0] << 16 | (DWORD)c[1] << 8 | (DWORD)c[2];
    }
    return livelyRows++;
}
struct Fill { const char* t[5]; int icon[4]; short code[4]; Fill(const char* a = NULL, const char* b = NULL, const char* c = NULL) { t[0] = a; t[1] = b; t[2] = c; t[3] = t[4] = NULL; for (int i = 0; i < 4; i++) { icon[i] = -1; code[i] = -1; } } };
static const Fill* fill; static float share = -1; static double running; static int without = -1;   // what the control being drawn shows; how far a progress bar is; seconds, for everything that goes round and round; a fixed picture to leave out
static void page(int blade, const Mx& m, float op); static float front_ = 1;              // front_: how much of a blade's first page is there; it goes when a page opens on the blade

// Up to the panel in the middle the page is a stack of nine colour gradients as large as the screen, without a single sharp line. They are drawn small and stretched: a quarter of the points or less, and no difference to be seen
static void softly()
{
    if (softEnd || !items || items >= ITEMS) return; for (int i = 0; i < items; i++) if (item[i].shape < 0) return; softEnd = items; Item& o = item[items++]; o.shape = -1; o.sheet = 3; o.first = hud::used; if (!hud::room()) return; const DWORD c = 0xffffffff; hud::put(0, 0, 0, 0, c, 0, 2); hud::put(W, 0, 1, 0, c, 0, 2); hud::put(W, H, 1, 1, c, 0, 2); hud::put(0, H, 0, 1, c, 0, 2);
}
static int panelToo = -1; static bool walled;                                             // the panel for a theme with pictures, another drawing than the plain one; walled: use it
static DWORD quarters = 15;                                                               // which parts of the ring in a message are lit: one for each player
static void walk(const Node& n, const Mx& parent, float op, int blend, float clock, float inner, float dw, float dh)   // clock: the time its own movements go by; inner: that of its children, below 0 = runs by itself; dw, dh: how much larger than drawn the parent is
{
    if (n.tag > 30 && n.tag < 40 && !(quarters >> (n.tag - 31) & 1)) return; float v[4], w = n.w, h = n.h, a = n.op, pos[3], sc[3], rot[4], piv[3], color[4], ft[2] = { n.ft[0], n.ft[1] }, fs[2] = { n.fs[0], n.fs[1] }, fr = n.fr; memcpy(pos, n.pos, 12); memcpy(sc, n.scale, 12); memcpy(rot, n.rot, 16); memcpy(piv, n.piv, 12); memcpy(color, n.color, 16); bool show = n.show != 0, colours = false; int visual = n.visual, pic = n.icon; Stop s[16];
    for (int i = 0; i < n.tracks; i++)
    {
        const Track& t = track[n.track + i]; value(t, clock, v); if (t.id >= STOP_COLOR) { if (!colours) { colours = true; memcpy(s, stop_ + n.stop, n.stops * sizeof(Stop)); } if (t.id < STOP_PLACE) memcpy(s[t.id - STOP_COLOR].c, v, 16); else s[t.id - STOP_PLACE].p = v[0]; continue; }
        switch (t.id) { case SHOW: show = v[0] > .5f; if (!show) return; break; case OPACITY: a = v[0]; break; case POSITION: memcpy(pos, v, 12); break; case SCALE: sc[0] = v[0]; sc[1] = v[1]; sc[2] = v[2] ? v[2] : 1; break; case ROTATION: memcpy(rot, v, 16); break; case PIVOT: memcpy(piv, v, 12); break; case WIDTH: w = v[0]; break; case HEIGHT: h = v[0]; break;
            case VISUAL: visual = (int)v[0]; break; case FILL_SCALE: fs[0] = v[0]; fs[1] = v[1]; break; case FILL_ROTATION: fr = v[0]; break; case FILL_MOVE: ft[0] = v[0]; ft[1] = v[1]; break; case COLOR: memcpy(color, v, 16); break; case PICTURE: pic = (int)v[0]; break; }
    }
    if (!show || (op *= a) <= .002f) return; if (n.own || (n.anchor & 5) == 5) w += dw; else if ((n.anchor & 5) == 4) pos[0] += dw; if (n.own || (n.anchor & 10) == 10) h += dh; else if ((n.anchor & 10) == 8) pos[1] += dh; if (n.blend) blend = n.blend;
    const Mx m = local(pos, sc, rot, piv) * parent; if (n.tag > 10 && n.tag < 20) { page(n.tag - 11, m, op); return; } if (n.tag == 20) { softly(); if (walled && panelToo >= 0) visual = panelToo; }
    if (n.tag > 40)                                                                      // the picture of a theme behind this blade: as large as fits, in the middle, never out of proportion. One of 1280 x 720 left a strip free above and below, which televisions of that time cut off; it gets 678 high, just enough for the whole screen
    {
        const int i = theme::at(n.tag - 41); if (i < 0) return; softly(); float k = min(w / theme::now.w[i], h / theme::now.h[i]); if (theme::now.h[i] * k > 600) k = max(k, 678.0f / theme::now.h[i]); const float pw = theme::now.w[i] * k, ph = theme::now.h[i] * k; if (run(9 + i)) patch(seen(m), (w - pw) / 2, (h - ph) / 2, pw, ph, 0, 0, 1, 1, hud::shade(0xffffff, op), 0, 2); return;
    }
    if (n.shape >= 0 && items < ITEMS)
    {
        Item& o = item[items++]; const Seen g = seen(m); const float kx = w / n.nat[0], ky = h / n.nat[1], cs = cosf(fr * .01745329f), sn = sinf(fr * .01745329f); ZeroMemory(o.v, sizeof o.v); o.shape = n.shape; o.blend = blend; o.ramp = ramps; float row = (float)n.ramp, rows = (float)head[11];
        for (int i = 0; i < 3; i++) { const float k = i == 0 ? kx : i == 1 ? ky : 1; o.v[i] = g.x[i] * k; o.v[4 + i] = g.y[i] * k; o.v[8 + i] = g.w[i] * k; }
        o.v[12] = fs[0] * cs / n.nat[0]; o.v[13] = -fs[1] * sn / n.nat[1]; o.v[14] = .5f + ft[0] - .5f * (fs[0] * cs - fs[1] * sn); o.v[16] = fs[0] * sn / n.nat[0]; o.v[17] = fs[1] * cs / n.nat[1]; o.v[18] = .5f + ft[1] - .5f * (fs[0] * sn + fs[1] * cs);
        if (fabsf(g.w[0] * w) + fabsf(g.w[1] * h) < 1e-4f) o.v[20] = (g.x[0] * g.y[1] - g.x[1] * g.y[0]) * kx * ky < 0 ? -(float)H / outH : (float)H / outH;
        if (colours && n.fill > 1) { const int k = gradient(s, n.stops); if (k >= 0) { row = (float)k; rows = LIVELY; o.ramp = lively[livelyNow]; } }
        for (int i = 0; i < 4; i++) o.p[i] = n.fill == 1 ? color[i] : 1; o.p[3] *= op; o.p[4] = (row + .5f) / rows; o.p[5] = n.fill == 3 ? 1.0f : 0.0f; o.p[6] = blend == 2 || blend == 3 ? 1.0f : 0.0f; o.p[7] = 0;
    }
    if (n.kind == 1) words(seen(m), w, h, n.text >= 0 ? text_ + n.text : fill && n.data < 5 ? fill->t[n.data] : NULL, n.size, n.gap, n.style, color, op, (DWORD)n.shadow);
    else if (n.kind == 2) { if (pic >= 0) { if (pic != without) picture(seen(m), 0, 0, w, h, pic, -1, op); } else if (fill && n.data < 4) picture(seen(m), 0, 0, w, h, fill->icon[n.data], fill->code[n.data], op); }
    if (visual >= 0) { const Node& q = node[visual]; const Mx k = local(q.pos, q.scale, q.rot, q.piv) * m; for (int i = 0; i < q.kids; i++) walk(node[q.kid + i], k, op * q.op, blend, 0, -1, w - q.w, h - q.h); }
    if (n.kids) { const float in = inner >= 0 ? inner : n.end <= 0 ? 0 : share >= 0 ? share * n.end : (float)fmod(running * 60, (double)n.end); for (int i = 0; i < n.kids; i++) walk(node[n.kid + i], m, op, blend, in, -1, w - n.w, h - n.h); }
}

// ---- controls: a drawing with named stretches of time, one for each state
static const Control* find(const char* name) { for (int i = 0; i < head[16]; i++) if (!strcmp(control_[i].name, name)) return &control_[i]; return NULL; }
static void control(const char* name, const char* state, float seconds, const Mx& m, float op, float x, float y, float w, float h, const Fill& f = Fill())   // w = 0: as large as drawn
{
    const Control* c = find(name); if (!c || op <= .002f) return; const State* s = NULL; for (int i = 0; i < c->n && !s; i++) if (!strcmp(state_[c->at + i].name, state)) s = &state_[c->at + i]; for (int i = 0; i < c->n && !s; i++) if (!strcmp(state_[c->at + i].name, "Normal")) s = &state_[c->at + i]; if (!s && c->n) s = &state_[c->at];
    float t = 0; if (s) { t = s->from + seconds * 60; if (t >= s->to) t = s->next < 0 ? s->to : s->loop && s->to > s->next ? s->next + fmodf(t - s->to, s->to - s->next) : s->next; }
    const Node& n = node[c->node]; const Fill* was = fill; fill = &f; walk(n, moved(x, y, m), op, 1, 0, t, (w > 0 ? w : n.w) - n.w, (h > 0 ? h : n.h) - n.h); fill = was;
}
static void label(const char* name, const char* t, const Mx& m, float op, float x, float y, float w, float h) { if (t && *t) control(name, "Normal", 0, m, op, x, y, w, h, Fill(t)); }
static void legend(const char* name, const char* word, const Mx& m, float op, float x, float y) { control(name, word ? "Normal" : "NormalDisable", 0, m, op, x, y, 0, 0, Fill(word)); }

// ---- the blades: which stretch of the original's one long timeline plays, and what comes after it
enum { BLADES = 5 }; static const int kTabOf[BLADES] = { 1, 3, 0, 2, 4 }, kBladeOf[WORLDS] = { 2, 0, 3, 1, 4 }; static const char* const kName[BLADES] = { "Marketplace", "Xbox LIVE", "Games", "Media", "System" };   // Homebrew lies on the Marketplace blade, Profile on Xbox LIVE
static const float kRight[4][2] = { { 1, 21 }, { 44, 68 }, { 94, 118 }, { 144, 168 } }, kLeft[4][2] = { { 22, 43 }, { 69, 93 }, { 119, 143 }, { 169, 191 } }, kOpen[5][2] = { { 192, 219 }, { 246, 272 }, { 302, 327 }, { 356, 382 }, { 408, 434 } }, kClose[5][2] = { { 220, 245 }, { 273, 301 }, { 328, 355 }, { 383, 407 }, { 435, 461 } }, kBoot[5][2] = { { 1253, 1298 }, { 462, 533 }, { 534, 615 }, { 904, 935 }, { 1090, 1140 } };
static float frame_, last, rate; static int at_ = -1; static bool playing, booting, opened;
static struct { int tab, depth; float in, out, since; DWORD serial; } deep;               // the page on the open blade
static struct Mark { int sel, was; float since; const Row* rows; } mark_[WORLDS + 1]; static short top[WORLDS][shell::MAX_DEPTH]; static float press_ = 9, asked_, toastFor; static bool tray; static float trayFor = 9, pulse; static struct { int now, was; float t; } hint[WORLDS + 1];
static void start(const float* k, float r) { frame_ = k[0]; last = k[1]; rate = r; playing = true; }
static void plan(float dt, int want, bool in)
{
    static const float kHeard[BLADES][2] = { { 1263, 0 }, { 497, 0 }, { 581, 534 }, { 0, 0 }, { 1101, 0 } };   // while a blade comes up at the start: where the second level is heard closing, and the third
    if (playing) { const float was = frame_; frame_ += dt * 60 * rate; if (booting) for (int i = 0; i < 2; i++) { const float k = kHeard[at_][i]; if (k && was <= k && frame_ > k) cue(i ? THIRD : CLOSED); } if (frame_ < last) return; frame_ = last; playing = false; booting = false; }
    if (opened && (want != at_ || !in)) { if (deep.depth) return; start(kClose[at_], 1); opened = false; cue(CLOSED); }
    else if (!opened && want != at_) { const int d = want > at_ ? 1 : -1; start(d > 0 ? kRight[at_] : kLeft[at_ - 1], abs(want - at_) > 1 ? 2.0f : 1.0f); cue(SWITCH + min(at_, at_ + d)); at_ += d; }
    else if (!opened && in) { start(kOpen[at_], 1); opened = true; cue(OPENED); }
}
static bool sub_; static int lent = -1, lentTab, go_ = -1;                                                 // lent: the blade that shows a page of another tab, lentTab; go_: the tab to go to
static void turn(int& tab, WORD hit)                                                     // the shoulder buttons, and left and right as long as no page is open; the blades have two ends
{
    if (go_ >= 0) { tab = go_; go_ = -1; return; } if (lent >= 0 && tab == lentTab && !shell::depth[tab]) { tab = kTabOf[lent]; lent = -1; return; } if (lent >= 0 && tab == lentTab) return; lent = -1; if (shell::depth[tab] || sub_ && tab == kTabOf[4]) return;   // like the original: an open page keeps the blades still
    const int b = kBladeOf[tab]; const WORD flatPad = shell::depth[tab] ? 0 : hit; if (b > 0 && (hit & XINPUT_GAMEPAD_LEFT_SHOULDER || flatPad & XINPUT_GAMEPAD_DPAD_LEFT)) tab = kTabOf[b - 1]; else if (b < BLADES - 1 && (hit & XINPUT_GAMEPAD_RIGHT_SHOULDER || flatPad & XINPUT_GAMEPAD_DPAD_RIGHT)) tab = kTabOf[b + 1];
}

// ---- the first pages: the original's entries where Jupiter has what they are for, by their names, order, pictures and descriptions; what only Jupiter has is behind one entry of its own
static bool hasCard(const Page& p) { return p.count && p.rows[0].id == tab_profile::CARD; }
struct Entry { const char *name, *text; int icon, tab, row; };                          // tab, row: the row of Jupiter's own first page that does it; row -2: the old Guide's chat page
struct Menu { Entry e[40]; int n; }; static Menu menu_[BLADES], own_; static int subAt, letters_ = -1; static int pick_[BLADES] = { 0, -1, -1, -1, 0 }, from_[BLADES]; static bool face_[BLADES];   // pick: the chosen one, -1 the gamer card
static bool into_, through_; static struct { char name[32]; const char* text; int blade, icon; } said_[32]; static int says;   // lent: the blade that shows a page of another tab
static void learn()
{
    static bool done; if (done) return; done = true; const Control* c = find("menu"); if (!c) return; static char all[4096]; strncpy_s(all, text_ + c->node, _TRUNCATE);
    for (char* p = all; *p && says < 32;) { char* f[4] = { p, "", "", "" }; int k = 1; while (*p && *p != 1) { if (*p == 2 && k < 4) { *p = 0; f[k++] = p + 1; } p++; } if (*p) *p++ = 0; said_[says].blade = atoi(f[0]); strcpy_s(said_[says].name, f[1]); char low[40]; strcpy_s(low, f[2]); _strlwr_s(low); said_[says].icon = low[0] ? icon(low) : -1; said_[says++].text = f[3]; }
}
static int rowOf(int tab, const char* name) { const Page& p = *shell::stack[tab][0]; for (int i = 0; i < p.count; i++) if (!strcmp(p.rows[i].name, name)) return i; return -1; }
static const char* capital(const char* s) { static char ring[64][64]; static int at; char* o = ring[at++ & 63]; int n = 0; bool first = true; for (; s[n] && n < 63; n++) { o[n] = first && s[n] >= 'a' && s[n] <= 'z' && !(!strncmp(s + n, "and ", 4) || !strncmp(s + n, "the ", 4)) ? s[n] - 32 : s[n]; first = s[n] == ' '; } o[n] = 0; return o; }   // the original writes its entries With Capitals
static int iconFor(const Row& r, int tab);
static void entry(Menu& m, int b, const char* name, int tab, const char* row, const char* text = NULL)
{
    const int i = row ? rowOf(tab, row) : -2; if (i == -1 || m.n >= 40) return; Entry& e = m.e[m.n++]; e.name = name; e.tab = tab; e.row = i; e.icon = -1; e.text = text ? text : row ? shell::stack[tab][0]->rows[i].detail : ""; for (int k = 0; k < says; k++) if (!strcmp(said_[k].name, name) && (said_[k].blade == b || b < 0)) { e.icon = said_[k].icon; if (said_[k].text[0]) e.text = said_[k].text; } if (e.icon < 0 && row) e.icon = iconFor(shell::stack[tab][0]->rows[i], tab);
}
static bool carded(int b) { return b > 0 && b < 4; }                                     // has the gamer card and the button for the tray
static bool banner(int b) { return b == 1 || b == 2; }                                 // the moving Xbox LIVE picture under the entries of these two blades
static bool stock(int t, int row)                                                        // is it behind one of the original's entries already
{
    for (int b = 0; b < BLADES; b++) for (int i = 0; i < menu_[b].n; i++) if (menu_[b].e[i].tab == t && menu_[b].e[i].row == row) return true; return false;
}
static void rest(int t, const char* only = NULL)                                         // Jupiter's own rows of a tab, in their order
{
    const Page& p = *shell::stack[t][0]; for (int i = 0; i < p.count && own_.n < 40; i++)
    {
        const Row& r = p.rows[i]; if (r.flags & shell::HEADER || only && strcmp(r.name, only) || t == 3 && (r.id == tab_profile::CARD || !strcmp(r.name, "Achievements") || !strcmp(r.name, "Sign out") || !strcmp(r.name, "Friends") || !strcmp(r.name, "Messages")) || stock(t, i)) continue;
        bool known = false; for (int k = 0; k < own_.n; k++) if (own_.e[k].tab == t && own_.e[k].row == i) known = true; if (known) continue; Entry& e = own_.e[own_.n++]; e.name = capital(r.name); e.text = r.detail; e.icon = iconFor(r, t); e.tab = t; e.row = i;
    }
}
static void collect()                                                                    // once a frame: the blades have what the original had; what only Jupiter has is behind "Jupiter" on the last one
{
    learn(); const bool in = hasCard(*shell::stack[3][0]); for (int b = 0; b < BLADES; b++) menu_[b].n = 0; own_.n = 0; Menu &shop = menu_[0], &live = menu_[1], &play = menu_[2], &media = menu_[3], &sys = menu_[4];
    for (int i = 0; i < market::ROOTS; i++) entry(shop, 0, market::kList[i], 1, market::kList[i]); entry(shop, 0, "Redeem Code", 1, "Redeem Code"); entry(shop, 0, "Active Downloads", 1, "Active Downloads"); entry(shop, 0, "Account Management", 3, "Account settings");
    const bool soon = !in && signin::underWay(); if (!in && !soon) entry(play, 2, "Create Gamer Profile", 3, "Create profile"); entry(play, 2, "Games Library", 0, "All games"); if (in) { entry(play, 2, "Achievements", 3, "Achievements"); entry(play, 2, "Played Games", 3, "Achievements"); }
    entry(media, 3, "Music", 2, "Music"); entry(media, 3, "Pictures", 2, "Pictures"); entry(media, 3, "Videos", 2, "Films");
    entry(sys, 4, "Console Settings", 4, "Console settings"); entry(sys, 4, "Family Settings", 4, "Family settings", "Opens the stock dashboard."); entry(sys, 4, "Memory", 4, "Storage"); entry(sys, 4, "Network Settings", 4, "Network"); entry(sys, 4, "Computers", 2, "Network share"); entry(sys, 4, "Xbox LIVE Vision", 4, "Xbox LIVE Vision", "Settings of the camera.");
    const bool local = rowOf(3, "Join Xbox LIVE") >= 0, off = rowOf(3, "Connect to Xbox LIVE") >= 0; letters_ = -1;
    if (soon) ; else if (!in) { entry(live, 1, "Join Xbox LIVE", 3, "Create profile"); entry(live, 1, "Recover Gamertag", 3, "Sign in"); } else if (local) entry(live, 1, "Join Xbox LIVE", 3, "Join Xbox LIVE"); else if (off) entry(live, 1, "Connect to Xbox LIVE", 3, "Connect to Xbox LIVE");
    else { entry(live, 1, "Messages", 3, "Messages"); entry(live, 1, "Friends", 3, "Friends"); HANDLE old = NULL; if (!XexGetModuleHandle("guide.xex", &old) && old) entry(live, 1, "Chat and IM", 3, NULL, "Talk to your friends in private chat channels."); const int r = rowOf(3, "Messages"); if (r >= 0 && shell::stack[3][0]->rows[r].detail[0]) letters_ = atoi(shell::stack[3][0]->rows[r].detail); }
    rest(4, "Dashboard settings"); rest(4, "Discord"); rest(1); rest(2); rest(3); rest(4);
    if (own_.n) { Entry& e = sys.e[sys.n++]; e.name = "Jupiter"; e.text = "Homebrew, plugins, Discord and everything else the old dashboard did not have."; e.icon = icon("ico_32x_systemset"); e.tab = 4; e.row = -3; } subAt = max(0, min(subAt, own_.n - 1));
    for (int b = 0; b < BLADES; b++) { const int most = menu_[b].n - 1 + (banner(b) ? 1 : 0); pick_[b] = max(carded(b) ? -1 : 0, min(pick_[b], most)); }
}
static void run(int b, const Entry& e)
{
    if (e.row == -3) { sub_ = true; subAt = 0; return; }
    if (e.row == -2) { XAM_PROC(706, DWORD, (DWORD), chat); if (chat) chat(prof::user); return; } HANDLE old = NULL; if (e.tab == 3 && prof::online(prof::user) && !XexGetModuleHandle("guide.xex", &old) && old)   // these pages belong to the old Guide
    {
        if (!strcmp(e.name, "Friends")) { XShowFriendsUI(prof::user); return; } if (!strcmp(e.name, "Messages")) { XShowMessagesUI(prof::user); return; } if (!strcmp(e.name, "Recent Players")) { XShowPlayersUI(prof::user); return; }
    }
    shell::chosen[e.tab][0] = e.row; if (!strcmp(e.name, "Achievements")) into_ = true; if (!shell::press(e.tab, XINPUT_GAMEPAD_A)) return; if (e.tab != kTabOf[b] && shell::depth[e.tab]) { lent = b; lentTab = e.tab; go_ = e.tab; }
}

// ---- the pages
static void follow(Mark& m, const Page& p, int sel, float dt) { if (m.rows != p.rows && m.rows == NULL) { m.sel = sel; m.was = -1; m.since = 9; } m.rows = p.rows; if (m.sel != sel) { m.was = m.sel; m.sel = sel; m.since = 0; } else m.since += dt; }
static const char* stateOf(const Mark& m, int i, float& t, bool free = true)              // of a row. free: nothing else has the focus
{
    if (i == m.sel && free) { if (press_ < .22f) { t = press_; return "Press"; } t = m.since; return "Focus"; } if ((i == m.was || i == m.sel) && m.since < .25f) { t = m.since; return "KillFocus"; } t = 0; return "Normal";
}
static void window(short& from, const Page& p, int sel, int rows) { int k = min((int)from, sel); if (k > 0 && k == sel && p.rows[k - 1].flags & shell::HEADER) k--; k = max(k, sel - rows + 1); from = (short)max(0, min(k, p.count - rows)); }
static const char* about(const Row& r, const Page& p) { static char s[340]; sprintf_s(s, r.detail[0] ? "%s\n%s" : "%s", r.name, r.detail); return s; }
static int iconFor(const Row& r, int tab)
{
    static const struct { const char *word, *name; } k[] = { { "disc", "opticalmedia" }, { "All games", "mygames" }, { "Arcade", "arcade" }, { "Demo", "demos" }, { "Indie", "demos" }, { "On Demand", "activedownloads" }, { "File manager", "folder" }, { "Homebrews", "mygames" }, { "Plugins", "systemitems" }, { "FTP", "network" }, { "Title updates", "activedownloads" }, { "Launch", "console" }, { "Now playing", "musicdisk" }, { "Stop the", "speaker" }, { "Storage", "hd" }, { "Discord", "messenger" }, { "Dashboard settings", "systemset" }, { "Console settings", "console" }, { "System information", "pc" }, { "Turn off", "error" }, { "Films", "mediagroup" }, { "Music", "songfile" }, { "Pictures", "camera" }, { "Redeem", "marketplace" }, { "Active Down", "activedownloads" }, { "USB", "usb" }, { "Network", "network" },
        { "Achievements", "achievements_white" }, { "Friends", "friend" }, { "Messages", "mail" }, { "Party", "buddies" }, { "Players", "players" }, { "Sign", "profiles" }, { "profile", "profiles" }, { "LIVE", "network" }, { "Avatar", "players" } }; static const char* const kElse[WORLDS] = { "ico_32x_controller", "ico_32x_folder", "ico_32x_mediagroup", "ico_32x_profiles", "ico_32x_systemset" };
    for (int i = 0; i < sizeof k / sizeof *k; i++) if (strstr(r.name, k[i].word)) { char s[40]; sprintf_s(s, "ico_32x_%s", k[i].name); return icon(s); } return icon(kElse[tab]);
}
static void legends(int t, const Mx& m, float op, const float* k)                        // k = places of X, A, B, Y
{
    const Page& p = *shell::page(t); const Row* r = shell::current(t); const char* a = shell::label(t, XINPUT_GAMEPAD_A); if (!shell::depth[t]) a = "Select"; else if (a && r && r->flags & shell::HOLD && !(r->flags & shell::PAGE)) a = hud::holdWord(a); else if (a && !strcmp(a, "Open")) a = "Select";
    if (p.player) a = "Select";
    legend("legend_Y", p.player && neon_visual::can() ? "Full Screen Visualization" : shell::depth[t] ? shell::label(t, XINPUT_GAMEPAD_Y) : NULL, m, op, k[6], k[7]); legend("legend_X", p.player ? "Change Music Source" : shell::depth[t] ? shell::label(t, XINPUT_GAMEPAD_X) : rowOf(3, "Sign out") >= 0 ? "Sign Out" : NULL, m, op, k[0], k[1]); legend("legend_B", shell::depth[t] ? "Back" : NULL, m, op, k[4], k[5]); legend("legend_A", a, m, op, k[2], k[3]);
}
static void empty(const Page& p, const Mx& m, float op, float x, float y, float w, float h, float lx, float ly)   // while a page loads, or has nothing
{
    if (p.state == shell::LOADING) { if (hud::s.wait > .35f || p.depth == 0) control("Loading_Large", "Normal", (float)fmod(running, 60.0), m, op, lx, ly, 0, 0); } else if (!p.count) label("XuiLabelCenterJustify", p.note[0] ? p.note : p.state == shell::FAILED ? "This could not be loaded" : "Nothing here yet", m, op, x, y, w, h);
}
static Mark pickMark[BLADES];
static void card(const Mx& m, float op, bool focus, int b)                                      // the gamer card on the first page of four blades
{
    const Page& p = *shell::stack[3][0]; const bool in = hasCard(p); float t = 0; const char* s = stateOf(pickMark[b], -1, t, focus || pickMark[b].sel != -1); const Mx c = moved(0, -6, m); control("btn_Gamercard", s, t, m, op, 0, -6, 339, 129); const Seen g = seen(c);
    if (!in) { char found[64] = "Create Gamer Profile"; const int n = prof::onDevices; if (signin::underWay()) strcpy_s(found, "Signing in"); else if (n > 0) sprintf_s(found, n == 1 ? "%d Profile Found" : "%d Profiles Found", n); label("Label_MetaHead_1line", "Sign In", c, op, -1, 0, 345, 47); picture(g, 12, 43, 64, 64, icon("ico_64x_defaultpicture"), -1, op); label("Label_Body_1line", p.count ? found : "", c, op, 77, 52, 270, 35); return; }
    const Row& r = p.rows[0]; const float gone = -81; const bool live = tab_profile::zone > 0; char score[24] = ""; const char* q = strstr(r.detail, " G"); if (q && q - r.detail < 20) { int n = 0; for (const char* z = r.detail; z < q; z++) if (*z >= '0' && *z <= '9') score[n++] = *z; score[n] = 0; }   // the card was drawn 426 wide, what hangs on its right side moves along
    control(live ? "card/face" : "card/off", "Normal", 0, c, op, 0, 0, 345, 0); label("Label_MetaHead_1line", r.name, c, op, live ? 7.0f : 1, live ? -2.0f : -3, 300, 35); picture(g, 16, 51, 64, 64, icon("ico_64x_defaultpicture"), r.image, op); picture(g, 87.7f, 67.7f, 32, 32, icon("gscore"), -1, op); label("Label_GCard", "amerscore", c, op, 111.5f, 65, 250, 47); label("Label_BodyRight", score, c, op, 120, 65, 292 + gone, 40);
    if (live)
    {
        static const char* const kZone[] = { "", "Recreation", "Pro", "Family", "Underground" }; label("XuiLabel", "Rep", c, op, 82, 35, 100, 48); label("XuiLabel", "Zone", c, op, 84, 96.3f, 100, 40); label("Label_BodyRight", kZone[tab_profile::zone], c, op, 90, 96.3f, 322 + gone, 35); picture(g, 380 + gone, 1, 34, 32, icon("friend_online"), -1, op);
        const float has = max(0.0f, (float)tab_profile::stars); for (int i = 0; i < 5; i++) { const float s = has - i, x = 194 + gone + 31.5f * i; if (s >= .125f) control(s >= .875f ? "card/full" : s >= .625f ? "card/75" : s >= .375f ? "card/50" : "card/25", "Normal", 0, c, op, x + 62.7f, 41.1f, 0, 0); picture(g, x + 58.9f, 37.7f, 32, 32, icon("star"), -1, op); } return;
    }
    char got[24] = "", games[24] = ""; for (int i = 1; i < p.count; i++) if (!strcmp(p.rows[i].name, "Achievements")) { const char *d = p.rows[i].detail, *e = strstr(d, " unlocked"), *b = strstr(d, ", "); if (e && e - d < 20) { memcpy(got, d, e - d); got[e - d] = 0; } if (b && (e = strstr(b + 2, " games")) != NULL && e - b - 2 < 20) { memcpy(games, b + 2, e - b - 2); games[e - b - 2] = 0; } }
    label("XuiLabel", "Games", c, op, 82.8f, 35.7f, 150, 44); label("Label_BodyRight", games, c, op, 189, 35.7f, 222 + gone, 38); label("XuiLabel", "Achievements", c, op, 82.8f, 96.7f, 180, 44); label("Label_BodyRight", got, c, op, 268, 96.7f, 143 + gone, 44);
}
static void bracket(int t, int now, int most, char* s, int cap)                          // the panel beside the list points at the chosen row; it slides from place to place
{
    if (hint[t].now != now) { hint[t].was = hint[t].now; hint[t].now = now; hint[t].t = 0; } const int a = hint[t].was + 1, b = now + 1; if (abs(a - b) == 1 && a > 0) sprintf_s(s, cap, "%dTo%d", a, b); else sprintf_s(s, cap, b > 1 ? "%dTo%dEnd" : "2To1End", b - 1, b);
}
static struct { DWORD state, media; } drive_;                                              // state: 0 empty, 1 closing, 2 open, 3 opening, 4 closed with a disc, 5 error; media: 0 not known yet, 1 Xbox 360 game, 2 original Xbox game, 3 not readable, 4 to 6 film, 7 music, 8 mixed
static void look()                                                                       // four times a second is enough for a tray
{
    static DWORD last; const DWORD now = GetTickCount(); if (last && now - last < 250) return; last = now; XAM_PROC(426, DWORD, (void), trayState); drive_.state = trayState ? trayState() : 5; DWORD title, extra; drive_.media = 0; if (games::XamLoaderGetMediaInfoEx) games::XamLoaderGetMediaInfoEx(&drive_.media, &title, &extra);
}
static const char* trayText(int& picture, short& own)                                    // the button says what the drive does, as the old dashboard words it
{
    const DWORD k = drive_.media; own = -1; picture = icon("ico_32x_eject"); if (!k) return drive_.state == 1 ? "Closing" : drive_.state == 2 ? "Close Tray" : drive_.state == 3 ? "Opening" : drive_.state == 4 ? "Reading" : "Open Tray";
    if (k == 1 || k == 2) { const int r = rowOf(0, "Play disc"); if (r < 0) return "Play Game"; const Row& w = shell::stack[0][0]->rows[r]; own = w.image; if (own < 0) picture = icon("ico_32x_controller"); return w.detail[0] ? w.detail : "Play Game"; }
    picture = icon("ico_32x_opticalmedia"); if (k >= 4 && k <= 6) return "Play DVD"; if (k == 7) return "Play CD"; if (k == 8) return "Mixed Media Disc"; picture = icon("ico_32x_notplayable"); return "Unplayable Disc";
}
static const char* trayWords()                                                           // beside the list while the button is chosen
{
    if (!drive_.media && drive_.state != 4) { for (int k = 0; k < says; k++) if (said_[k].blade == -2) return said_[k].text; return ""; } int i; short c; return trayText(i, c);
}
static void pressTray()
{
    if (!drive_.media) { if (drive_.state < 4) HalOpenCloseODDTray(drive_.state < 2); return; }   // 1 = out, 0 = in
    if (drive_.media == 1 || drive_.media == 2) { const int r = rowOf(0, "Play disc"); if (r >= 0) { shell::chosen[0][0] = r; shell::press(0, XINPUT_GAMEPAD_A); } }
    else if (drive_.media < 8 && drive_.media != 3) shell::toast("Jupiter can't play this disc yet");
}
static void shadeOver(const Seen& g, float x, float y, float w, float h, DWORD rgb, float a) { if (a < .004f || !run(0)) return; const DWORD c = hud::shade(rgb, a); hud::flat(at(g, x, y), at(g, x + w, y), at(g, x + w, y + h), at(g, x, y + h), c, c, c, c); }
static void artwork(int a, const Mx& c, float x, float y, float w, float h, float op, bool title)
{
    const Seen g = seen(c); shadeOver(g, x, y, w, h, 0x3c1408, op * .35f); if (market::art[a].loaded && market::art[a].mix >= 1) { __lwsync(); market::art[a].live = 1 - market::art[a].live; market::art[a].mix = 0; market::art[a].loaded = 0; }
    if (market::art[a].loaded == 0) market::art[a].mix = min(1.0f, market::art[a].mix + pulse / .5f); else if (market::art[a].mix < 1) market::art[a].mix = 1;
    for (int k = 0; k < 2; k++) { const int which = k ? market::art[a].live : 1 - market::art[a].live; const float o = k ? op * market::art[a].mix : op * (market::art[a].mix < 1 ? 1.0f : 0); if (o < .004f || !market::art[a].item[which] || !k && market::art[a].loaded) continue; if (!run(4 + a * 2 + which)) return; patch(g, x, y, w, h, .002f, .002f, .998f, .998f, hud::shade(0xffffff, o), 0, 2); }
    const market::Item* i = market::art[a].item[market::art[a].live]; if (title && i) { shadeOver(g, x, y + h - 44, w, 44, 0, op * .55f); static const float white[4] = { .95f, .95f, .95f, 1 }; words(seen(moved(x + 12, y + h - 40, c)), w - 24, 36, i->title, 18, 0, ONE_LINE | MIDDLE, white, op, 0); }
}
static void store(const Mx& c, float op, bool here)                                       // the Marketplace blade: four large buttons, three small ones, two pictures
{
    static const char* const kBig[4] = { "ico_64x_insidexbox", "ico_64x_downloads", "ico_64x_controller", "ico_64x_trailersfolder_white" }; const Menu& e = menu_[0]; float when = 0; if (here) { market::watched = GetTickCount() | 1; market::want(0, 1); }
    for (int i = 0; i < e.n; i++) { const char* st = stateOf(pickMark[0], i, when); if (i < 4) { const float y = 4 + i * 73.6f; control("btn_Gamercard", st, when, c, op, -4, y, 348, 70); picture(seen(c), 8, y + 5, 56, 56, icon(kBig[i]), -1, op); label("XuiLabel", e.e[i].name, c, op, 62, y + 24, 280, 40); } else { Fill f(e.e[i].name); f.icon[0] = e.e[i].icon; control("btn_1line_icon", st, when, c, op, 0, 301.0f + (i - 4) * 45, 338, 47, f); } }
    artwork(market::BIG, c, 355, 4, 346, 290, op, true); artwork(market::BANNER, c, 355, 302, 346, 80, op, false);
}
static void page(int b, const Mx& m, float op)                                           // the first page of a blade, called from within the drawing of the blade itself
{
    static const float kHead[5] = { 229, 191, 226, 264, 304 }, kBox[4][2] = { { 220, 152 }, { 182, 152 }, { 221, 151 }, { 258, 151 } }, kLegend[5][8] = { { 214, 639, 503, 639, 485, 611, 233, 611 }, { 176, 639, 465, 639, 447, 611, 195, 611 }, { 216, 639, 505, 639, 487, 611, 235, 611 }, { 257, 639, 546, 639, 528, 611, 276, 611 }, { 292, 639, 581, 639, 563, 611, 311, 611 } };
    const int t = kTabOf[b]; const Page& p = *shell::stack[t][0]; const bool here = b == at_; if ((op *= front_) <= .002f) return; label("Label_Head", kName[b], m, op, kHead[b], 96, 420, 47); if (here && !shell::depth[t]) legends(t, m, op, kLegend[b]);
    const Menu& e = menu_[b]; const bool last = banner(b); const int sel = pick_[b], n = e.n, rows = b == 4 ? 9 : last ? 3 : 5; const bool free = !tray || !here; char s[24]; float when = 0; static const Row none = { 0 }; (void)none; if (!b) { store(moved(kBox[0][0], kBox[0][1], m), op, here); return; }
    if (b < 4) { const Mx c = moved(kBox[b][0], kBox[b][1], m); card(c, op, sel < 0 && free, b); if (b == 1) picture(seen(c), 439, 15, 160, 100, icon("livelogo"), -1, op); else picture(seen(c), 439, 0, 165, 107.8f, icon("xboxlogo"), -1, op * .75f); { int own; short code; const char* say = trayText(own, code); Fill f(say); f.icon[0] = own; f.code[0] = code; const char* st = tray && here ? press_ < .16f ? "Press" : "Focus" : trayFor < .17f ? "KillFocus" : "Normal"; control("btn_tray", st, tray && press_ < .16f ? press_ : trayFor, c, op, 2, 386, 694, 47, f); } }
    const Mx c = b < 4 ? moved(kBox[b][0], kBox[b][1], m) : m; const float x = b < 4 ? 8.0f : 297, y = b < 4 ? 130.0f : 153, w = b < 4 ? 330.0f : 342, step = 45; if (n <= 0 && b) { empty(p, c, op, x, y + 40, w, 183, x + w * .5f - 50, y + 60); return; }
    int& from = from_[b]; if (sel >= 0 && sel < n) from = max(sel - rows + 1, min(from, sel)); from = max(0, min(from, n - rows));
    for (int i = from; i < min(n, from + rows); i++) { const Entry& q = e.e[i]; Fill f(q.name); f.icon[0] = q.icon; const char* st = stateOf(pickMark[b], i, when, free); control("btn_1line_icon", st, when, c, op, x, y + (i - from) * step, w, 47, f); }
    if (b == 1 && letters_ >= 0) for (int i = from; i < min(n, from + rows); i++) if (!strcmp(e.e[i].name, "Friends")) { char k[12]; sprintf_s(k, "%d", letters_); picture(seen(c), x + 236, y + (i - from) * step + 7, 32, 32, icon("ico_32x_mail"), -1, op); label("XuiLabel", k, c, op, x + 284, y + (i - from) * step + 7, 60, 34); }
    if (last) { const char* st = stateOf(pickMark[b], n, when, free); control("banner", "Normal", 0, c, op, 0, 273, 0, 0); control("btn_Gamercard", st, when, c, op, 0, 272, 345, 96); }
    if (n > rows) { const float ax = b < 4 ? x + w - 34 : x + w - 60; const float ay = y + rows * step - (last ? 7 : 2); if (from > 0) control("scr_ScrollEndUp", "ScrollMore", 0, c, op, ax - 27, ay, 0, 0); if (from + rows < n) control("scr_ScrollEndDown", "ScrollMore", 0, c, op, ax, ay, 0, 0); }
    const bool onRow = sel >= 0 && sel < n && free; const char* words_ = tray && here ? trayWords() : sel < 0 ? "" : sel < n ? e.e[sel].text : ""; const bool news = free && (sel < 0 || sel >= n); if (news) for (int k = 0; k < says; k++) if (said_[k].blade == (b ? -1 : -3)) words_ = said_[k].text; char t0[400]; sprintf_s(t0, news && b && words_[0] ? "Xbox LIVE\n%s" : "%s", words_);
    if (onRow) bracket(t, sel - from, rows, s, sizeof s); else { strcpy_s(s, "Default"); hint[t].now = -2; } const Fill f(t0); if (b < 4) control("metaScene_1line_GamesMid", s, onRow ? hint[t].t : 0, c, op, 353, 130, 345, 240, f); else control("metaScene_1line", s, hint[t].t, c, op, 653, 153, 342, 453, f);
}

// "Now Playing" and "Edit Current Playlist": which part has the focus, and where in it
enum { TRANSPORT, BAR, SONGS_, VOLUME }; enum { NP_PLAY, NP_BEFORE, NP_STOP, NP_AFTER, NP_MODE, NP_VOLUME, NP_BUTTONS };
struct Spot { int zone, back, button, column, song, from, was, now; float since; }; static Spot np, ed; static float percent_; static int listed, playingAt;   // back: the part that the list goes back to; was, now: what lost the focus and what has it; percent_: of the volume, while the slider is open
static void spot(Spot& s, int now) { if (s.now != now) { s.was = s.now; s.now = now; s.since = 0; } else s.since += pulse; }
static const char* stateAt(const Spot& s, int what, float& t) { if (what == s.now) { if (press_ < .2f) { t = press_; return "Press"; } t = s.since; return "Focus"; } if (what == s.was && s.since < .25f) { t = s.since; return "KillFocus"; } t = 0; return "Normal"; }
static void songs(Spot& s, const Mx& m, float op, bool edit)                             // nine at a time
{
    enum { SEEN = 9 }; char t[SEEN][64]; if (media_music::faced) { EnterCriticalSection(&media_music::faceDoor); listed = media_music::queue.n; playingAt = media_music::queue.at; if (!edit && s.zone != SONGS_) s.song = playingAt; s.song = max(0, min(s.song, listed - 1)); s.from = max(0, min(max(s.song - SEEN + 1, min(s.from, s.song)), listed - SEEN)); for (int i = 0; i < SEEN && s.from + i < listed; i++) strcpy_s(t[i], media_music::queue.title[s.from + i]); LeaveCriticalSection(&media_music::faceDoor); } else listed = 0;
    const float y0 = edit ? 153.0f : 159; for (int i = 0; i < SEEN && s.from + i < listed; i++)
    {
        const int k = s.from + i; const float y = y0 + i * 45; float when; const char* st = edit ? s.zone == SONGS_ && k == s.song ? "Focus" : "Normal" : stateAt(s, 1000 + k, when); if (edit) when = (float)fmod(running, 60.0);
        { const Fill f = edit ? Fill(NULL, NULL, t[i]) : Fill(t[i]); control(edit ? "btn_PlaylistEdit" : "btn_2ndList", st, when, m, op, 579, y, 420, 47, f); } if (!edit && k == playingAt && hud::mu.f.loaded) control("equalizer_small", hud::mu.f.playing ? "Normal" : "NormalDisable", (float)fmod(running, .9), m, op, 926, y + 7, 0, 0);
    }
    if (edit) for (int i = 0; i < SEEN && s.from + i < listed; i++) for (int c = 0; c < 3; c++)   // move down, move up, delete
    {
        static const char* const kPic[3] = { "bt_dn", "bt_up", "bt_dlt" }; const int k = s.from + i; float when; const char* q = stateAt(s, 1000 + k * 4 + c, when); const Mx small_ = { { { .8f, 0, 0 }, { 0, .8f, 0 }, { 0, 0, 1 }, { 886.0f + c * 40, y0 + 7 + i * 45, 0 } } }; const Mx b = small_ * m;
        if (c == 0 && k == listed - 1 || c == 1 && !k) q = q[0] == 'F' || q[0] == 'P' ? "FocusDisable" : "NormalDisable"; Fill f; f.icon[0] = icon(kPic[c]); control("btn_Playlist_Icon", q, when, b, op, 0, 0, 0, 0, f);
    }
    if (listed > SEEN) { const float y = edit ? 572.0f : 575; if (s.from > 0) control("scr_ScrollEndUp", "ScrollMore", 0, m, op, 942, y, 0, 0); if (s.from + SEEN < listed) control("scr_ScrollEndDown", "ScrollMore", 0, m, op, 965, y - 2, 0, 0); }
    if (listed) { char n[32]; sprintf_s(n, "%d of %d", s.song + 1, listed); label("Label_Sub", n, m, op, 591, 564, 344, 47); }
}
static void editList(const Page& p, const Mx& m, float op)                               // 1030_EditPlaylist
{
    spot(ed, ed.zone == SONGS_ ? 1000 + ed.song * 4 + ed.column : ed.button); songs(ed, m, op, true);
    for (int i = 0; i < p.count; i++) { float when; const char* st = stateAt(ed, i, when); if (!listed && i < 2) st = "NormalDisable"; control("XuiButton", st, when, m, op, 144, 153.0f + i * 45, 400, 47, Fill(p.rows[i].name)); }
}
static void player(const Page& p, const Mx& m, float op)                                 // 1028_NowPlaying
{
    const media_music::Face& f = hud::mu.f; const DWORD now = media_music::place(f); char s[32];
    control("Metapane", "Normal", 0, m, op, 143, 146.7f, 420, 451); const Seen g = seen(m);
    if (!neon_visual::can()) { if (run(0)) { const hud::P2 a = at(g, 153.2f, 247), b = at(g, 553.2f, 541.5f), c = { b.x, a.y }, d = { a.x, b.y }; const DWORD k = hud::shade(0, op); hud::flat(a, c, b, d, k, k, k, k); } }
    else                                                                                 // the visualizer in the places of the original scene, 1028_NowPlaying: black, the picture of 400 x 230 (stretched by 1.14), the black that fades into it from above, the corners with LB and RB
    {
        neon_visual::slotSeen = GetTickCount() | 1; control("music/back", "Normal", 0, m, op, 0, 0, 0, 0); if (neon_visual::smallReady && run(8)) patch(g, 153.2f, 319.6f, 400, 262.2f, 0, 0, 1, 1, hud::shade(0xffffff, op), 0, 2); control("music/front", "Normal", 0, m, op, 0, 0, 0, 0);
        picture(g, 162.2f, 551.2f, 32, 32, icon("ico_32x_lb"), -1, op * .5f); picture(g, 513.2f, 551.2f, 32, 32, icon("ico_32x_rb"), -1, op * .5f);
    }
    label("Label_Sub_white_music", f.artist[0] ? f.artist : "Unknown artist", m, op / .7f, 159.1f, 251.5f, 384, 35); label("Label_MetaHead_1line_white", f.title, m, op, 154.2f, 279.9f, 389, 35);
    share = f.length && f.known ? sat((float)now / f.length) : 0; control("prgbr_Nowplaying", "Normal", 0, m, op, 147.2f, 320, 334, 28); share = -1; if (f.known) media_files::timeText(s, sizeof s, now / 1000); else strcpy_s(s, "-:--"); label("Label_Sub_white_music", s, m, op / .7f, 477, 315, 76, 35);
    spot(np, np.zone == SONGS_ ? 1000 + np.song : np.zone == TRANSPORT ? np.button : 100 + np.zone); songs(np, m, op, false); float when; const char* st = stateAt(np, 100 + BAR, when); control("btn_2ndList", listed ? st : "NormalDisable", when, m, op, 155.3f, 202, 395, 43, Fill("Edit or Save Playlist"));
    if (np.zone == VOLUME) { const Mx c = moved(154.5f, 158.6f, m); control("slider/frame", "Normal", 0, c, op, 0, 0, 0, 0); control("slider/body", "Focus", percent_ / 60, c, op, 0, 0, 0, 0); picture(g, 505.25f, 160.9f, 32, 32, icon("btn_32x_volume"), -1, op); }
    else
    {
        const Mx half = { { { .95f, 0, 0 }, { 0, .95f, 0 }, { 0, 0, 1 }, { 153.25f, 156, 0 } } }, row = half * m; static const float kX[NP_BUTTONS] = { 0, 67.5f, 135.2f, 203.2f, 270.1f, 337 }; const char* const pic[NP_BUTTONS] = { f.playing ? "btn_32x_pause" : "btn_32x_play", "btn_32x_last", "btn_32x_stop", "btn_32x_next", f.shuffle ? "bt_shuffle" : "bt_normal", "btn_32x_volume" };
        for (int i = 0; i < NP_BUTTONS; i++) { Fill q; q.icon[0] = icon(pic[i]); st = stateAt(np, i, when); control("btn_MusicNav_Small", st, when, row, op, kX[i], 0, 0, 0, q); }
    }
    if (!neon_visual::can() && run(0)) { const hud::P2 a = at(g, 265, 352); if (hud::mu.mix < 1) hud::coverAt(1 - hud::mu.live, a.x, a.y, 200, 0, op); hud::coverAt(hud::mu.live, a.x, a.y, 200, 0, op * (hud::mu.mix < 1 ? hud::mu.mix : 1)); }   // the cover stands where the original drew its dancing lights
}
enum { ACROSS = 6, CELLS = 18 }; static bool grid(int t, const Page& p) { return t == 3 && p.kind == tab_profile::GAME && p.count > 0 && p.state != shell::LOADING; }   // the achievements of a game: pictures side by side
static int cells(const Page& p) { int n = p.count; while (n > 0 && p.rows[n - 1].flags & shell::DIM) n--; return n; }
static void achievements(int d, const Page& p, const Mx& m, float op)
{
    const Page& q = *shell::stack[3][d - 1]; const int mine = shell::chosen[3][d - 1], left = max(0, min(mine - 1, q.count - 3)), n = cells(p), sel = max(0, min(shell::chosen[3][d], n - 1)); const Mark& k = mark_[WORLDS]; float when = 0; char s[40];
    for (int i = left; i < min(q.count, left + 3); i++) { Fill f; f.icon[0] = icon("ico_64x_defaultpicture"); f.code[0] = q.rows[i].image; control("btn_Achievements", i == mine ? "Focus" : "Normal", i == mine ? (float)fmod(running, 60.0) + .22f : 0, m, op, 162.9f, 239.4f + (i - left) * 99, 0, 0, f); }
    bracket(WORLDS, mine - left, 3, s, sizeof s); control("metaScene_Achievements", s, 9, m, op, 309.8f, 239.4f, 639, 357, Fill("")); if (left > 0) control("scr_ScrollEndUp", "ScrollMore", 0, m, op, 225, 580, 0, 0); if (left + 3 < q.count) control("scr_ScrollEndDown", "ScrollMore", 0, m, op, 250, 580, 0, 0);
    control("Metapane", "Normal", 0, m, op, 304.1f, 153, 680, 80); label("Label_Body_1line", p.title, m, op, 310.2f, 158, 420, 35); if (n <= 0) return;
    const Row& r = p.rows[sel]; label("Label_Body_1line", r.name, m, op, 310.2f, 190, 470, 35); const char *g = strstr(r.detail, " G"), *w = strstr(r.detail, "Unlocked "); if (g && g - r.detail < 12) { memcpy(s, r.detail, g - r.detail); s[g - r.detail] = 0; label("XuiLabelRightJustify", s, m, op, 740.6f, 190, 206, 35); picture(seen(m), 940, 191, 32, 32, icon("gscore"), -1, op); } if (w) label("XuiLabelRightJustify", w + 9, m, op, 726.6f, 158, 247, 35);
    short& from = top[3][d]; int row = from / ACROSS; const int at = sel / ACROSS; if (at < row) row = at; if (at > row + 2) row = at - 2; from = (short)(row * ACROSS);
    for (int i = from; i < min(n, from + CELLS); i++) { const Row& a = p.rows[i]; Fill f; f.icon[0] = icon(!strcmp(a.name, "Secret achievement") ? "secretachievement" : a.image < 0 ? "unearnedachievement" : "ico_64x_defaultpicture"); f.code[0] = a.image; const char* st = stateOf(k, i, when); control("btn_Grid_64xImage", st, when, m, op, 322.7f + (i - from) % ACROSS * 110, 250.2f + (i - from) / ACROSS * 100.5f, 0, 0, f); }
    if (from > 0) control("scr_ScrollEndUp", "ScrollMore", 0, m, op, 905, 572, 0, 0); if (from + CELLS < n) control("scr_ScrollEndDown", "ScrollMore", 0, m, op, 930, 572, 0, 0);
}
static bool rich(const Page& p) { if (p.tab == 1 && p.kind == market::STORE) return p.count > 0; if (!p.pictures) return false; int n = 0; for (int i = 0; i < p.count && n < 2; i++) if (p.rows[i].image >= 0) n++; return n > 1 || p.count < 2; }   // rows with pictures; a page of facts with a single one is a plain list
static const char* const* sourceOf(const Row& r)                                          // a row of the media pages: its small picture and the large one beside the list
{
    static const char* const k[][3] = { { "Now playing", "ico_32x_musicdisk", "ico_96x_musicdisk" }, { "Stop the", "ico_32x_speaker", "ico_96x_music" }, { "Shuffle", "ico_32x_shuffle", "ico_96x_music" }, { "Artists", "ico_32x_artist", "ico_96x_music" }, { "Albums", "ico_32x_musicdisk", "ico_96x_musicdisk" }, { "Songs", "ico_32x_songfile", "ico_96x_music" }, { "Playlists", "ico_32x_playlist", "ico_96x_music" }, { "Folders", "ico_32x_folder", "ico_96x_folder" }, { "Music library", "ico_32x_hd", "ico_96x_hd" }, { "Hard drive", "ico_32x_hd", "ico_96x_hd" }, { "USB", "ico_32x_usb", "ico_96x_usb" }, { "All Games", "ico_32x_mygames", "ico_64x_controller" }, { "Xbox LIVE Arcade", "ico_32x_arcade", "ico_64x_controller" }, { "Indie Games", "ico_32x_buddies", "ico_64x_controller" }, { "Xbox Originals", "ico_32x_controller", "ico_64x_controller" }, { "Game Demos", "ico_32x_demos", "ico_64x_downloads" }, { "", "ico_32x_pc", "ico_96x_pc" } };
    int i = 0; while (k[i][0][0] && _strnicmp(r.name, k[i][0], strlen(k[i][0]))) i++; return k[i] + 1;
}
static bool sources(int t, const Page& p) { return t == 1 && p.kind == market::SECTIONS || t == 2 && (p.kind == tab_media::MUSIC || p.kind == tab_media::DRIVE_LIST || p.kind == tab_media::NET); }   // like "Select Source"
static bool shelf(int t, const Page& p) { return t == 0 && p.pictures; }                 // a list of games: like "My Games"
static int beside(const Page& q, int sel, int by)                                          // the next list in that direction, round in a circle
{
    for (int i = 0; i < q.count; i++) { sel = (sel + by + q.count) % q.count; if (q.rows[sel].flags & shell::PAGE) break; } return sel;
}
static void strip(int d, const Mx& m, float op)                                          // above it: the lists of the page before, the open one in front
{
    const Page& q = *shell::stack[0][d - 1]; const int sel = shell::chosen[0][d - 1]; static const float on[4] = { .92f, .92f, .92f, 1 }, off[4] = { .06f, .06f, .06f, .55f }; float x = 153; int n; const float em = 20 * 4 / 3.0f; if (sel >= q.count) return; const bool list = (q.rows[sel].flags & shell::PAGE) != 0;
    for (int i = sel; x < 1010; ) { const char* s = i == sel && !list ? shell::stack[0][d]->title : capital(q.rows[i].name); const float w = letters::lay(0, s, n) * em, left = 1 - sat((x + w - 960) / 100); words(seen(moved(x, 136, m)), w + 8, 64, s, 20, 0, ONE_LINE | MIDDLE | (i == sel ? SHADOW : 0), i == sel ? on : off, op * left, 0x80000000); x += w + 44; if (!list) return; i = beside(q, i, 1); if (i == sel) break; }
    const int i = beside(q, sel, -1); if (i != sel) { const char* s = capital(q.rows[i].name); const float w = letters::lay(0, s, n) * em; words(seen(moved(109 - w, 136, m)), w + 8, 64, s, 20, 0, ONE_LINE | MIDDLE, off, op * .6f, 0); }
}
static void games(int d, const Page& p, const Mx& m, float op)                           // rows of 42, the chosen one of 72 with a larger picture; beside them what is known about it
{
    enum { SEEN = 8 }; const int sel = shell::chosen[0][d]; short& from = top[0][d]; window(from, p, sel, SEEN); const Mark& k = mark_[WORLDS]; const float in = sat(k.since * 60 / 13), out = 1 - in; float y = 206, when = 0; strip(d, m, op); int spot = 0;
    for (int i = from; i < min(p.count, from + SEEN); i++)
    {
        const Row& r = p.rows[i]; if (r.flags & shell::HEADER) { label("Label_Sub", r.name, m, op / .75f, 150, y + 6, 405, 32); y += 42; continue; } const float grow = i == sel ? in : i == k.was ? out : 0; const char* st = stateOf(k, i, when); Fill f(r.name); f.icon[0] = icon("ico_32x_controller"); f.code[0] = r.image; if (i == sel) spot = i - from;
        control("btn_twoline_btmAlign", r.flags & shell::DIM ? i == sel ? "FocusDisable" : "NormalDisable" : st, when, m, op, 144, y, 420, 44 + 28 * grow, f); y += 42 + 30 * grow;
    }
    char s[340]; bracket(WORLDS, spot, SEEN, s, sizeof s); control("metaScene_2lineFocus_Mid", s, hint[WORLDS].t, m, op, 564, 206, 300, 390, Fill("")); control("Metapane", "Normal", 0, m, op, 569, 203, 405, 390); control("games/face", "Normal", 0, m, op, 142, 196, 0, 0);
    int all = 0, now = 0; for (int i = 0; i < p.count; i++) if (!(p.rows[i].flags & shell::HEADER)) { all++; if (i <= sel) now++; } char n[40]; sprintf_s(n, "%d of %d", now, all); label("Label_SubRight", n, m, op, 226, 569, 250, 47); if (p.count > SEEN) { if (from > 0) control("scr_ScrollEndUp", "ScrollMore", 0, m, op, 505, 578, 0, 0); if (from + SEEN < p.count) control("scr_ScrollEndDown", "ScrollMore", 0, m, op, 533, 578, 0, 0); }
    const Row& r = p.rows[sel]; if (r.flags & shell::HEADER) return; label("Label_Body_1line", tab_games::sort(r.data, capital(p.title)), m, op, 572.5f, 208.9f, 387, 34); picture(seen(m), 589.3f, 258, 64, 64, icon("ico_64x_defaultpicture"), r.image, op); label("Label_Body_V", r.name, m, op, 661.3f, 257, 298, 60.9f); label("XuiLabel", "Description", m, op, 572, 337, 403, 44);
    sprintf_s(s, r.detail[0] && p.tip[0] ? "%s\n\n%s" : "%s%s", r.detail, p.tip); label("XuiLabel", s, m, op, 577, 374, 390, 205);
}
static void inside(int t, int d, const Mx& m, float op)                                  // a page on the open blade
{
    static const float kLegend[8] = { 146, 639, 573, 639, 555, 611, 165, 611 }; const Page& p = *shell::stack[t][d]; label("Label_Head", shelf(t, p) ? "My Games" : grid(t, p) ? "Achievements" : t == 3 && d == 1 && p.kind == tab_profile::GAMES ? "Played Games" : p.player ? "Now Playing" : t == 4 && lent < 0 ? capital(p.title) : p.title, m, op, 156, 96, 855, 47); if (d == shell::depth[t]) legends(t, m, op, kLegend); if (p.player && (p.count || hud::mu.f.loaded)) { player(p, m, op); return; } if (p.kind == shell::QUEUE && p.count) { editList(p, m, op); return; }
    if (p.state == shell::LOADING || !p.count) { empty(p, m, op, 335, 295.5f, 450, 183, 510, 335); return; }
    if (grid(t, p)) { achievements(d, p, m, op); return; } if (shelf(t, p)) { games(d, p, m, op); return; } const int sel = shell::chosen[t][d], rows = rich(p) ? 6 : 9; const float step = rich(p) ? 70.0f : 45.0f; short& from = top[t][d]; window(from, p, sel, rows); const Mark& k = mark_[WORLDS]; float when = 0; const bool source = sources(t, p);
    for (int i = from; i < min(p.count, from + rows); i++)
    {
        const Row& r = p.rows[i]; const float y = 153 + (i - from) * step; const char* st = stateOf(k, i, when); const bool dim = (r.flags & shell::DIM) != 0; if (r.flags & shell::HEADER) { label("Label_Sub", r.name, m, op / .75f, 150, y + (rich(p) ? 30 : 12), 405, 32); continue; }
        if (rich(p)) { Fill f(r.name, r.detail); f.icon[3] = icon("ico_64x_defaultpicture"); f.code[3] = r.image; without = icon("gscore"); control("btn_twoline-icon_RightText", dim ? i == sel ? "FocusDisable" : "NormalDisable" : st, when, m, op, 144, y - 2, 855, 72, f); without = -1; }
        else if (r.flags & shell::TOGGLE) { const bool lit = (r.flags & shell::ON) != 0, has = i == sel; control("XuiCheckbox", dim ? lit ? "NormalCheckDisable" : "NormalDisable" : has ? lit ? "FocusCheck" : "Focus" : lit ? "NormalCheck" : "Normal", has && !lit ? k.since : 9, m, op, 144, y, 420, 48, Fill(r.name)); }
        else if (source) { Fill f(r.name); f.icon[0] = icon(sourceOf(r)[0]); control("btn_1line_icon", dim ? i == sel ? "FocusDisable" : "NormalDisable" : st, when, m, op, 144, y, 420, 47, f); }
        else control("XuiButton", dim ? i == sel ? "FocusDisable" : "NormalDisable" : st, when, m, op, 144, y, 420, 47, Fill(r.name));
    }
    int all = 0, now = 0; for (int i = 0; i < p.count; i++) if (!(p.rows[i].flags & shell::HEADER)) { all++; if (i <= sel) now++; } char s[340]; sprintf_s(s, "%d of %d", now, all); if (rich(p)) label("Label_Sub", s, m, op, 155, 573, 200, 32);
    if (p.count > rows) { control("scr_ScrollEndUp", from > 0 ? "ScrollMore" : "Normal", 0, m, op, 505, 573, 0, 0); control("scr_ScrollEndDown", from + rows < p.count ? "ScrollMore" : "Normal", 0, m, op, 533, 573, 0, 0); }
    const Row& r = p.rows[sel]; if (!rich(p) && !(r.flags & shell::HEADER)) { char q[24]; bracket(WORLDS, sel - from, rows, q, sizeof q); if (source) { control("metaScene_1line", q, hint[WORLDS].t, m, op, 579, 153, 420, 450, Fill("")); label("Label_Body_1line", r.name, m, op, 584, 153, 405, 34); picture(seen(m), 722, 196, 96, 96, icon(sourceOf(r)[1]), -1, op); label("XuiLabel", r.detail, m, op, 584, 312, 390, 205); return; } if (t == 1 && p.kind == market::PRODUCT) { const market::Item& i = market::shown; control("metaScene_1line", q, hint[WORLDS].t, m, op, 579, 153, 420, 450, Fill("")); picture(seen(m), 586, 160, 64, 64, icon("ico_64x_defaultpicture"), market::shownImage, op); label("Label_Body_V", r.id == market::GET ? i.title : r.detail, m, op, 660, 160, 320, 64); label("XuiLabel", i.text, m, op, 584, 236, 400, 350); return; } char screen[64] = ""; if (t == 4 && p.kind == change::MODES) change::screenNow(screen); const char* rating = t == 4 ? family::now(p.kind) : ""; const bool choice = t == 4 && (screen[0] || rating[0] || p.kind >= change::FIRST && p.kind < change::LAST); Fill f(t == 4 && (choice || r.detail[0]) ? "Current Setting" : r.name, NULL, p.tip); f.t[4] = screen[0] ? screen : rating[0] ? rating : choice ? change::value(p.kind) : r.detail; control("metaScene_1line", q, hint[WORLDS].t, m, op, 579, 153, 420, 450, f); }   // the panel points at the row: what is set now, and what it is about
    if (hud::s.hold > 0) { share = hud::s.hold; control("XuiProgressBar", "Normal", 0, m, op, 624, 550, 0, 0); share = -1; }
}

enum { SUB = 100 };                                                                      // the depth of the page "Jupiter", which is no page of the shell
static short subFrom; static Mark subMark;
static void jupiter(const Mx& m, float op)
{
    enum { SEEN = 9 }; label("Label_Head", "Jupiter", m, op, 156, 96, 855, 47); legend("legend_X", NULL, m, op, 146, 639); legend("legend_A", "Select", m, op, 573, 639); legend("legend_B", "Back", m, op, 555, 611); legend("legend_Y", NULL, m, op, 165, 611); const int n = own_.n; if (!n) return;
    subFrom = (short)max(0, min(max(subAt - SEEN + 1, min((int)subFrom, subAt)), n - SEEN)); float when = 0; char s[40];
    for (int i = subFrom; i < min(n, subFrom + SEEN); i++) { Fill f(own_.e[i].name); f.icon[0] = own_.e[i].icon; const char* st = stateOf(subMark, i, when); control("btn_1line_icon", st, when, m, op, 144, 153.0f + (i - subFrom) * 45, 420, 47, f); }
    if (n > SEEN) { control("scr_ScrollEndUp", subFrom > 0 ? "ScrollMore" : "Normal", 0, m, op, 505, 573, 0, 0); control("scr_ScrollEndDown", subFrom + SEEN < n ? "ScrollMore" : "Normal", 0, m, op, 533, 573, 0, 0); }
    bracket(WORLDS, subAt - subFrom, SEEN, s, sizeof s); control("metaScene_1line", s, hint[WORLDS].t, m, op, 579, 153, 420, 450, Fill("")); label("Label_Body_1line", own_.e[subAt].name, m, op, 584, 153, 405, 34); label("XuiLabel", own_.e[subAt].text, m, op, 584, 200, 390, 300);
}
static bool stealSub(int step, int down, WORD& hit)
{
    if (hit & XINPUT_GAMEPAD_B) { sub_ = false; hud::heard.back = true; } else if (deep.depth == SUB && own_.n)
    {
        if (step) { const int n = own_.n; int to = subAt + down; if (to < 0 || to >= n) to = step == 1 ? (to + n) % n : subAt; if (to != subAt) { subAt = to; hud::heard.move = true; } }
        else if (hit & XINPUT_GAMEPAD_A) { hud::heard.select = true; hud::s.flash = 1; run(4, own_.e[subAt]); }
    }
    hit &= ~(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y); return true;
}
static void box(float dt)                                                                // questions and long work: the message box of the old Guide, from the right
{
    static bool question; static char said[256]; static int option = -1; static float since; const hud::P2 none = { 0, 0 }; (void)none; const bool ask = shell::asking(), work = hud::s.work > .5f, up = ask || work; if (ask) question = true; else if (work) question = false; if (up) strcpy_s(said, ask ? hud::s.askText : hud::s.workText);
    asked_ = hud::toward(asked_, up ? 1.0f : 0.0f, dt * 60 / 16.5f); if (asked_ <= 0) { option = -1; return; } if (option != hud::s.option) { option = hud::s.option; since = 0; } since += dt; const float x = lerp(1500, 800, up ? bend(asked_, 0, 100, 50) : bend(asked_, 0, 100, 50)); sheetOver(0, .5f * asked_);
    view = kHud; control("hud/ErrorHUD", "Normal", 0, kNone, 1, x, -55, 0, 0); const Mx m = moved(x + 61, 0, kNone); const float white[4] = { 1, 1, 1, 1 }, ink[4] = { .06f, .06f, .06f, 1 }; const Page& p = *shell::page(hud::s.tab); words(seen(moved(105, 54, m)), 379, 47, p.title, 24, 0, ONE_LINE | MIDDLE, white, 1, 0); picture(seen(m), 65, 61, 32, 32, icon(question ? "ico_32x_warning" : "xenonlogo"), -1, 1); words(seen(moved(70, 122, m)), 420, 350, said, 20, 0, 0, ink, 1, 0);
    if (question) { for (int i = 0; i < 2; i++) { const bool has = i == hud::s.option; control("hud/XuiButton", has ? press_ < .2f ? "Press" : "Focus" : since < .24f ? "KillFocus" : "Normal", has && press_ < .2f ? press_ : since, m, 1, 65, i ? 530.0f : 483, 420, 47, Fill(i ? hud::s.askNo : hud::s.askYes)); } if (hud::s.askHold > 0) { share = hud::s.askHold; control("hud/XuiProgressBar", "Normal", 0, m, 1, 65, 440, 420, 30); share = -1; } }
    else if (hud::s.part >= 0) { share = sat(hud::s.partSeen); control("hud/XuiProgressBar", "Normal", 0, m, 1, 65, 440, 420, 30); share = -1; } else control("hud/Loading_Large", "Normal", 0, m, 1, 209.5f, 346.5f, 0, 0);
    legend("hud/legend_B", question ? hud::s.askNo : shell::work.cancel ? "Stopping" : "Stop", m, 1, 41, 623); if (question) legend("hud/legend_A", hud::s.askHoldNeeded && !hud::s.option ? hud::holdWord(hud::s.askYes) : "Select", m, 1, 62, 651); view = kDash;
}

static int across(const Frame& f)                                                        // left and right, once and then again and again while held
{
    static int was; static float held; const int side = f.held & XINPUT_GAMEPAD_DPAD_RIGHT || f.lx > 18000 && abs(f.lx) > abs(f.ly) ? 1 : f.held & XINPUT_GAMEPAD_DPAD_LEFT || f.lx < -18000 && abs(f.lx) > abs(f.ly) ? -1 : 0; if (side != was) { was = side; held = 0; return side; } if (side && (held += f.dt) > .4f) { held -= .11f; return side; } return 0;
}
static void loudness(const Frame& f, int by)                                             // like the original's: one per cent, and the longer it is held the faster
{
    static float held; const int side = f.held & XINPUT_GAMEPAD_DPAD_RIGHT || f.lx > 18000 ? 1 : f.held & XINPUT_GAMEPAD_DPAD_LEFT || f.lx < -18000 ? -1 : 0; if (by && held <= 0) { held = .0001f; percent_ += side; } else if (side) { held += f.dt; percent_ += side * held * 10 * f.dt * 10; } else held = 0;
    static LONG told = -1; percent_ = max(0.0f, min(100.0f, percent_)); const LONG now = (LONG)(percent_ + .5f); if (side && now != told) { told = now; InterlockedExchange(&media_music::wantExact, now); } if (!side) told = -1;
}
static void otherSource(int t)                                                           // "Change Music Source": the page Music, wherever the player was opened
{
    while (shell::depth[t] && !(t == 2 && shell::page(t)->kind == tab_media::MUSIC)) shell::back(t); if (shell::depth[t]) return; const int b = kBladeOf[2]; for (int i = 0; i < menu_[b].n; i++) if (!strcmp(menu_[b].e[i].name, "Music")) { if (t == 2) run(b, menu_[b].e[i]); else { shell::chosen[2][0] = menu_[b].e[i].row; if (shell::press(2, XINPUT_GAMEPAD_A)) { lent = kBladeOf[t]; lentTab = 2; go_ = 2; } } return; }
}
static void stealPlayer(const Frame& f, int t, int step, int down, WORD& hit)
{
    const int side = across(f); const bool a = (hit & XINPUT_GAMEPAD_A) != 0; Spot& s = np; const Spot old = s;
    if (hit & XINPUT_GAMEPAD_X) { hud::heard.select = true; otherSource(t); hit &= ~(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y); return; }
    if (s.zone == VOLUME)
    {
        loudness(f, side); if (a || hit & XINPUT_GAMEPAD_B) { s.zone = TRANSPORT; (a ? hud::heard.select : hud::heard.back) = true; hit &= ~XINPUT_GAMEPAD_B; } else if (step && down > 0 && listed) s.zone = BAR;
    }
    else if (step) { if (s.zone == SONGS_) s.song = max(0, min(listed - 1, s.song + down)); else if (s.zone == TRANSPORT && down > 0 && listed) s.zone = BAR; else if (s.zone == BAR && down < 0) s.zone = TRANSPORT; }
    else if (side) { if (s.zone == SONGS_) { if (side < 0) s.zone = s.back; } else if (s.zone == TRANSPORT && (side < 0 || s.button < NP_BUTTONS - 1)) s.button = max(0, s.button + side); else if (side > 0 && listed) { s.back = s.zone; s.zone = SONGS_; s.song = playingAt; } }
    else if (a)
    {
        static const WORD kPress[NP_VOLUME] = { XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_BACK, XINPUT_GAMEPAD_DPAD_RIGHT, XINPUT_GAMEPAD_X }; hud::heard.select = true; hud::s.flash = 1;
        if (s.zone == SONGS_) media_music::want(media_music::JUMP, s.song); else if (s.zone == BAR) { if (listed) { ZeroMemory(&ed, sizeof ed); ed.was = -1; ed.now = -2; ed.song = playingAt; shell::openPlayer(t, true); } } else if (s.button == NP_VOLUME) { s.zone = VOLUME; percent_ = (float)media_music::percent(); } else shell::press(t, kPress[s.button]);
    }
    if (!listed && (s.zone == BAR || s.zone == SONGS_)) s.zone = TRANSPORT; if (!a && (old.zone != s.zone || old.button != s.button || old.song != s.song && s.zone == SONGS_)) hud::heard.move = true; hit &= ~(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_Y);
}
static void stealEdit(const Frame& f, int t, int step, int down, WORD& hit)
{
    const int side = across(f); Spot& s = ed; const Spot old = s; const Page& p = *shell::page(t);
    if (!listed) { s.zone = TRANSPORT; s.button = 2; } else if (step) { if (s.zone == SONGS_) s.song = max(0, min(listed - 1, s.song + down)); else s.button = max(0, min(p.count - 1, s.button + down)); }
    else if (side) { if (s.zone != SONGS_) { if (side > 0) { s.zone = SONGS_; s.column = 0; } } else if (side < 0 && !s.column) s.zone = TRANSPORT; else s.column = min(2, s.column + side); }
    else if (hit & XINPUT_GAMEPAD_A && p.count)
    {
        hud::heard.select = true; hud::s.flash = 1; if (s.zone != SONGS_) { shell::chosen[t][shell::depth[t]] = s.button; shell::press(t, XINPUT_GAMEPAD_A); }
        else if (s.column == 2) media_music::want(media_music::DROP, s.song); else { const int by = s.column ? -1 : 1; if (s.song + by >= 0 && s.song + by < listed) { media_music::want(media_music::MOVE, s.song, by); s.song += by; } }
    }
    if (!(hit & XINPUT_GAMEPAD_A) && (old.zone != s.zone || old.button != s.button || old.column != s.column || old.song != s.song)) hud::heard.move = true; hit &= ~(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y | XINPUT_GAMEPAD_START);
}
static bool steal(const Frame& f, int step, int down, WORD& hit)                              // the button for the disc tray lies below the list, on the first page of every blade but System
{
    const bool a = (hit & XINPUT_GAMEPAD_A) != 0; const int t = hud::s.tab; const Page& p = *shell::page(t);
    if (p.player && neon_visual::can() && neon_visual::smallReady && hit & (XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER)) neon_visual::change(hit & XINPUT_GAMEPAD_RIGHT_SHOULDER ? 1 : -1);
    if (p.player && hit & XINPUT_GAMEPAD_Y && neon_visual::can()) { neon_visual::open(); hit &= ~XINPUT_GAMEPAD_Y; return true; }
    if (p.player && p.count) { stealPlayer(f, t, step, down, hit); return true; } if (p.kind == shell::QUEUE) { stealEdit(f, t, step, down, hit); return true; }
    if (grid(t, p) && deep.depth)                                                        // in the grid all four directions move
    {
        static int was; static float held; const int side = f.held & XINPUT_GAMEPAD_DPAD_RIGHT || f.lx > 18000 && abs(f.lx) > abs(f.ly) ? 1 : f.held & XINPUT_GAMEPAD_DPAD_LEFT || f.lx < -18000 && abs(f.lx) > abs(f.ly) ? -1 : 0; int by = 0; if (side != was) { was = side; held = 0; by = side; } else if (side && (held += f.dt) > .4f) { held -= .11f; by = side; }
        int& sel = shell::chosen[t][shell::depth[t]]; const int n = cells(p), col = sel % ACROSS; int to = sel; if (step) to = down > 0 ? sel + ACROSS < n ? sel + ACROSS : sel / ACROSS < (n - 1) / ACROSS ? n - 1 : sel : sel >= ACROSS ? sel - ACROSS : sel; else if (by) to = by > 0 ? col < ACROSS - 1 && sel + 1 < n ? sel + 1 : sel : col > 0 ? sel - 1 : sel;
        if (to != sel) { sel = to; hud::heard.move = true; } if (a && !step) return false; return step != 0;
    }
    if (shelf(t, p) && deep.depth == 1 && shell::depth[t] == 1)                         // left and right change the list, as the strip above it shows
    {
        static int was; const int side = f.held & XINPUT_GAMEPAD_DPAD_RIGHT || f.lx > 18000 && abs(f.lx) > abs(f.ly) ? 1 : f.held & XINPUT_GAMEPAD_DPAD_LEFT || f.lx < -18000 && abs(f.lx) > abs(f.ly) ? -1 : 0; const int by = side != was ? side : 0; was = side; const Page& q = *shell::stack[0][0]; const int at = shell::chosen[0][0], to = by && at < q.count && q.rows[at].flags & shell::PAGE ? beside(q, at, by) : at; if (to != at) { shell::back(0); shell::chosen[0][0] = to; shell::press(0, XINPUT_GAMEPAD_A); hud::heard.move = true; hit = 0; return true; } return false;
    }
    if (shell::depth[t]) { tray = false; return false; } if (sub_ && t == kTabOf[4]) return stealSub(step, down, hit);
    const int b = kBladeOf[t], n = menu_[b].n, all = n + (banner(b) ? 1 : 0); int& sel = pick_[b]; if (n <= 0) return false; bool gone = false;
    if (hit & XINPUT_GAMEPAD_X) { const int r = rowOf(3, "Sign out"); if (r >= 0) { shell::chosen[3][0] = r; shell::press(3, XINPUT_GAMEPAD_A); hud::heard.select = true; } }
    if (tray) { if (step && down < 0) { tray = false; trayFor = 0; hud::heard.move = true; pickMark[b].since = 0; } else if (a) { pressTray(); hud::heard.select = true; press_ = 0; } gone = true; }
    if (!gone && step) { if (down > 0 && sel == all - 1) { if (carded(b) && step == 1) { tray = true; trayFor = 0; hud::heard.move = true; } else if (!carded(b) && step == 1) { sel = 0; hud::heard.move = true; } } else { const int to = down > 0 ? sel + 1 : max(carded(b) ? -1 : 0, sel - 1); if (to != sel) { sel = to; hud::heard.move = true; } } }
    else if (!gone && a)
    {
        hud::heard.select = true; hud::s.flash = 1; if (sel < 0) { if (prof::user != prof::NO_USER) { XAM_PROC(725, DWORD, (DWORD, XUID, DWORD), show); if (show) show(prof::user, prof::online(prof::user) ? prof::xuidOf(prof::user, 2) : prof::xuidOf(prof::user, 1), 0); } else { const int r = rowOf(3, "Sign in"); if (r >= 0) { shell::chosen[3][0] = r; shell::press(3, XINPUT_GAMEPAD_A); } } }
        else if (sel < n) run(b, menu_[b].e[sel]); else go_ = kTabOf[0];   // what it advertised was in the Marketplace
    }
    hit &= ~(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y); return true;
}
// Jupiter's own short messages go to the console's pop-up. With the old Guide in place that one is all original: page, drawing, movement, picture, sound and place come out of the files of 6770. false: draw it here, as before
static bool popUp(const char* t)                                                         // NULL: only get ready, asking the hard drive takes a moment
{
    static int files = -1; if (files < 0) files = GetFileAttributesA("game:\\media\\guide\\xam.xzp") != 0xffffffff;
    HANDLE old = NULL; if (XexGetModuleHandle("guide.xex", &old) || !old) old = NULL; XAM_PROC(656, void, (DWORD, DWORD, ULONGLONG, const WCHAR*, void*), queue); XAM_PROC(659, void, (BOOL*, BOOL*, BOOL*, BOOL*), options); if (!t || !files || !old || !queue || !options) return false; BOOL o[4] = { 0 }; options(o, o + 1, o + 2, o + 3); if (!o[0]) return false;   // switched off by the user: ours still has to be seen
    char a[128]; strcpy_s(a, t); const int n = (int)strlen(a); if (letters::width(0, 11 * 4 / 3.0f, a) > 300) { int cut = -1; for (int i = 0; i < n; i++) if (a[i] == ' ' && (cut < 0 || abs(i - n / 2) < abs(cut - n / 2))) cut = i; if (cut > 0) a[cut] = '\n'; }   // two lines at most, like the original's
    static WCHAR w[128]; sys::widen(w, 128, a); queue(3, prof::user < 4 ? prof::user : XUSER_INDEX_ANY, 2, w, NULL); return true;   // 3: a plain message with generic.png
}
static void build(const Frame& f)
{
    const float dt = f.dt; const int t = f.dir->tab, want = lent >= 0 && t == lentTab && shell::depth[t] ? lent : kBladeOf[t], d = shell::depth[t] ? shell::depth[t] : sub_ && t == kTabOf[4] ? SUB : 0; collect(); look(); { const Page& p = *shell::page(t); if (!p.player && p.kind != shell::QUEUE) { ZeroMemory(&np, sizeof np); np.was = -1; np.now = -2; } }
    if (into_ && d == 1 && t == 3) { const Page& p = *shell::stack[3][1]; if (p.state != shell::LOADING) { into_ = false; if (p.count && p.rows[0].flags & shell::PAGE) { shell::chosen[3][1] = 0; through_ = shell::press(3, XINPUT_GAMEPAD_A); } } } else if (through_ && t == 3 && d == 1) { through_ = false; shell::back(3); } if (!d && lent < 0 && go_ < 0) through_ = into_ = false; running += dt; pulse = dt; hud::ox = hud::oy = 0; hud::dim = 1; items = softEnd = 0; press_ = hud::s.flash > .99f ? 0 : press_ + dt; trayFor += dt; static int tabWas = -1; if (t != tabWas) { tabWas = t; tray = false; } if (d) tray = false; front_ = hud::toward(front_, d || opened ? 0.0f : 1.0f, dt * 60 / 13);
    if (at_ < 0) { at_ = want; start(kBoot[at_], 1); booting = true; opened = false; ZeroMemory(&deep, sizeof deep); }
    if (deep.depth && (deep.tab != t || deep.depth != d)) { if ((deep.out += dt * 60 / 5) >= 1) deep.depth = 0; } else { deep.out = 0; deep.since += dt; } plan(dt, want, d > 0); if (!deep.depth && opened && !playing && want == at_ && d) { deep.tab = t; deep.depth = d; deep.since = 0; deep.out = 0; mark_[WORLDS].rows = NULL; }
    hint[WORLDS].t += dt; for (int i = 0; i < WORLDS; i++) { hint[i].t += dt; Mark& k = pickMark[i]; if (k.sel != pick_[i]) { k.was = k.sel; k.sel = pick_[i]; k.since = 0; } else k.since += dt; } if (deep.depth == SUB) { if (mark_[WORLDS].rows == NULL && !deep.since) { subMark.sel = subAt; subMark.was = -1; subMark.since = 9; } if (subMark.sel != subAt) { subMark.was = subMark.sel; subMark.sel = subAt; subMark.since = 0; } else subMark.since += dt; hud::ROWS = 9; } else if (deep.depth) { const Page& p = *shell::stack[deep.tab][deep.depth]; if (p.count) { follow(mark_[WORLDS], p, shell::chosen[deep.tab][deep.depth], dt); hud::ROWS = grid(deep.tab, p) ? CELLS : shelf(deep.tab, p) ? 8 : rich(p) ? 6 : 9; } } else hud::ROWS = t == 4 ? 9 : 5;
    livelyNow = (livelyNow + 1) % 3; livelyRows = 0; D3DLOCKED_RECT r; livelyAt = NULL; if (SUCCEEDED(lively[livelyNow]->LockRect(0, &r, NULL, 0))) { livelyAt = (BYTE*)r.pBits; livelyPitch = r.Pitch; }
    { static const Control* c = find("panel/2"); panelToo = c ? c->node : -1; walled = theme::now.n > 0 && at_ != 0; } view = kDash; walk(node[head[max(1, min(3, settings::now.skin))]], kNone, 1, 1, 0, frame_, 0, 0); if (deep.depth) { const float op = sat((deep.since * 60 - 13) / 17) * (1 - sat(deep.out)); if (deep.depth == SUB) jupiter(kNone, op); else inside(deep.tab, deep.depth, kNone, op); }
    box(dt); static LONG said = shell::toastLine.serial; static bool away, ready_; if (!ready_) { ready_ = true; popUp(NULL); } if (said != hud::s.toastSerial) { said = hud::s.toastSerial; away = popUp(hud::s.toastText); } if (!away && hud::s.toast > 0 && hud::s.toastText[0]) { view = kHud; const bool here = hud::s.toastFor > 0; static bool was; static float since; if (here != was) { was = here; since = 0; } since += dt; Fill q(hud::s.toastText); quarters = prof::user < 4 ? 1 << prof::user : 15; control("hud/scr_Notification", here ? "TransTo" : "TransFrom", since, kNone, 1, 504, 620, 361, 61, q); view = kDash; }
    sheetOver(0, hud::s.gone); if (livelyAt) lively[livelyNow]->UnlockRect(0); livelyAt = NULL;
#ifdef TEST_FAKE
    if (f.index % 120 == 0) sys::logf("blades: frame %.0f, %d items, %d gradients, %u vertices\n", frame_, items, livelyRows, hud::used);
#endif
}
static void draw(const Frame&)
{
    hud::state(); int kind = -1, blend = -1, pics = -1; D3DTexture* ramp = NULL; if (softEnd) { dev->SetRenderTarget(0, softRT); dev->Clear(0, NULL, D3DCLEAR_TARGET, 0xff000000, 0, 0); }
    for (int i = 0; i < items; i++)
    {
        const Item& o = item[i];
        if (softEnd && i == softEnd)
        {
            dev->Resolve(D3DRESOLVE_RENDERTARGET0, NULL, soft, NULL, 0, 0, NULL, 0, 0, NULL); dev->SetRenderTarget(0, postRT); hud::bind(); dev->SetTexture(1, soft); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); dev->DrawPrimitive(D3DPT_QUADLIST, o.first, 1); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE); kind = 0; pics = 3; blend = -1; continue;
        }
        if (o.shape < 0)
        {
            UINT end = hud::drawn; for (int k = i + 1; k < items; k++) if (item[k].shape < 0) { end = item[k].first; break; } if (end <= o.first) continue; if (kind != 0) { hud::bind(); kind = 0; pics = -1; ramp = NULL; } if (blend != 0) { dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA); dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD); blend = 0; }
            if (pics != o.sheet) dev->SetTexture(1, o.sheet >= 9 ? theme::now.tex[o.sheet - 9] : o.sheet == 8 ? neon_visual::small_ : o.sheet >= 4 ? market::art[(o.sheet - 4) / 2].tex[o.sheet & 1] : o.sheet == 2 ? sheet : hud::sheet); pics = o.sheet; dev->DrawPrimitive(D3DPT_QUADLIST, o.first, (end - o.first) / 4); continue;
        }
        if (kind != 1) { dev->SetVertexDeclaration(decl); dev->SetStreamSource(0, vb, 0, 28); dev->SetIndices(ib); dev->SetVertexShader(vs); dev->SetPixelShader(ps); kind = 1; ramp = NULL; } if (ramp != o.ramp) dev->SetTexture(0, ramp = o.ramp);
        if (blend != o.blend)                                                            // the colours arrive multiplied with their opacity
        {
            blend = o.blend; dev->SetRenderState(D3DRS_SRCBLEND, blend == 2 ? D3DBLEND_ZERO : D3DBLEND_ONE); dev->SetRenderState(D3DRS_DESTBLEND, blend == 2 ? D3DBLEND_SRCCOLOR : blend >= 3 ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA); dev->SetRenderState(D3DRS_BLENDOP, blend == 3 ? D3DBLENDOP_MIN : blend == 4 ? D3DBLENDOP_MAX : blend == 6 ? D3DBLENDOP_REVSUBTRACT : D3DBLENDOP_ADD);
        }
        dev->SetVertexShaderConstantF(0, o.v, 6); dev->SetPixelShaderConstantF(0, o.p, 2); const Shape& s = shape_[o.shape]; dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, s.v, 0, s.n, s.i, s.c / 3);
    }
    dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD); dev->SetIndices(NULL); hud::rest();
}
static hud::Skin kSkin = { build, draw, steal };
static bool wear()                                                                       // once a frame, before the interface is updated: follows the setting. true: this look is on
{
    const bool want = settings::now.skin > 0 && bring(); if (want == on()) return want; hud::skin = want ? &kSkin : NULL; letters::wear(want); if (want) at_ = -1; else { hud::ROWS = 6; hud::s.snap = true; } return want;
}
static void load() { if (settings::now.skin > 0) bring(); }
}
