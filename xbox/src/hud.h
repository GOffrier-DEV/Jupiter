// The floating interface, drawn over the finished picture: five blade edges, the open one holds the page that shell.h has for it.
// One vertex stream, one draw call, four textures (two of letters.h, little pictures, and the picture of the song). Everything important is inside the 90% title-safe area (64..1216, 36..684).
#pragma once
#include "hud_vs.h"
#include "hud_ps.h"
namespace hud
{
static int ROWS = 6;                                                                    // rows of a list on screen; another look has its own number
static struct Skin { void (*build)(const Frame&); void (*draw)(const Frame&); bool (*steal)(const Frame&, int step, int down, WORD& hit); } *skin;   // a whole other look (blades.h): it draws everything itself, the behaviour below stays. steal: true = it used the pad for something of its own
enum { COUNTED = 12, PLACES = 64, MAX_VERTS = 12000, COVER = media_cover::COVER_SIDE };
using letters::MEDIUM; using letters::SEMI; using letters::RING; using letters::SOLID; using letters::Glyph; using letters::glyph; using letters::atlas; using letters::atlasW; using letters::atlasH; using letters::atlasSpread; using letters::width; using letters::fitting;
using shell::Page; using shell::Row;
static const char* const kTabs[WORLDS] = { "Games", "Homebrew", "Media", "Profile", "System" };
static const DWORD kHue[WORLDS] = { 0x8DC669, 0xE8974E, 0x8BA9C9, 0xD3A860, 0xA992CB }, kPale[WORLDS] = { 0xDCEBD2, 0xF6DFCB, 0xDAE4EE, 0xF0E3CB, 0xE5DDF0 };
static const DWORD kPlate = 0x050806, kText = 0xCDD3CA, kBright = 0xECEFE8, kInk = 0x0A0E0B, kRed = 0xB3131B;

struct Vert { float x, y, u, v; DWORD col; float gain, bias; };
struct P2 { float x, y; };
static D3DTexture *sheet, *covers; static D3DVertexShader* vs; static D3DPixelShader* ps; static D3DVertexDeclaration* decl; static Stream<Vert> stream;
static Vert* out; static UINT used, drawn; static float ox, oy, dim, edgeL = -1e6f, edgeR = 1e6f;                     // where vertices go, offset and opacity applied to everything, and the soft edges of text that scrolls

// what sound.h listens to; valid for the frame after update()
static struct { bool move, select, back, ask; } heard;
struct PicturePlace { short code; UINT last; float a, gain; }; static PicturePlace place_[PLACES]; static short wanted = -1; static UINT tick;   // what each place in the picture texture holds and when it was last shown

static struct
{
    int tab, deep; float show, intro, wait, level[WORLDS];                               // tab and page whose list is on screen, list opacity, seconds since it appeared, seconds it has been loading; level = depth, moving smoothly
    float railX[WORLDS], open[WORLDS], label[WORLDS];
    float at, scroll; short top[WORLDS][shell::MAX_DEPTH]; bool snap;                    // chosen row and first visible row, moving smoothly; where every page was scrolled to
    float idle, quiet, drift, bump[2], nudge, flash, hold, sweep, actFor, still, clicked, gone, awayFor; bool holding, away; char going[128];
    int titleTab, page; float titleA; WORD dir; float repeat, heldFor, pageRepeat;
    float ask, askHold, askH, optionY; int option; LONG askSerial; bool askHoldNeeded; char askText[256], askYes[24], askNo[24];
    float work, workFor, part, partSeen; char workText[96]; float toast, toastFor; LONG toastSerial; char toastText[128];
    char place[24]; const Row* placeOf; int placeAt, placeN;
} s;

static void load()
{
    const D3DVERTEXELEMENT9 e[] = { { 0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
        { 0, 16, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0 }, { 0, 20, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1 }, D3DDECL_END() };
    CHECK(dev->CreateVertexDeclaration(e, &decl)); CHECK(dev->CreateVertexShader(g_hud_vs, &vs)); CHECK(dev->CreatePixelShader(g_hud_ps, &ps));
    stream.create(MAX_VERTS); s.tab = s.titleTab = -1; for (int i = 0; i < PLACES; i++) place_[i].code = -1;
    CHECK(dev->CreateTexture(512, 512, 1, 0, D3DFMT_LIN_A8R8G8B8, 0, &sheet, NULL));       // 8 x 8 places, colours as they are in the file: the target holds display values too
    CHECK(dev->CreateTexture(2 * COVER, COVER + media_cover::TINY, 1, 0, D3DFMT_LIN_A8R8G8B8, 0, &covers, NULL));   // two pictures side by side, the one on screen and the next; below each the same one small
}

// ---- drawing
static float toward(float v, float to, float step) { return v < to ? min(to, v + step) : max(to, v - step); }
static float follow(float v, float to, float dt, float speed) { v = to + (v - to) * expf(-dt * speed); return fabsf(v - to) < .05f ? to : v; }
static DWORD mix(DWORD a, DWORD b, float k)
{
    DWORD r = 0; for (int i = 0; i < 24; i += 8) { const float x = (float)(a >> i & 255), y = (float)(b >> i & 255); r |= (DWORD)(x + (y - x) * k + .5f) << i; } return r;
}
static DWORD shade(DWORD rgb, float a) { return rgb | (DWORD)(sat(a * dim) * 255 + .5f) << 24; }
static void put(float x, float y, float u, float v, DWORD col, float gain, float bias) { out->x = x + ox; out->y = y + oy; out->u = u; out->v = v; out->col = col; out->gain = bias == .5f ? gain * outH / H : gain; out->bias = bias; out++; }   // more pixels, sharper edges; sequential writes only
static bool room() { if (used + 4 > MAX_VERTS) return false; used += 4; return true; }

static DWORD edge(DWORD col, float x) { const float k = min(sat((x - edgeL + 4) / 16), sat((edgeR - x) / 16)); return k >= 1 ? col : (col & 0xffffff) | (DWORD)((col >> 24) * k) << 24; }
static void cell(float u0, float v0, float u1, float v1, float x, float y, float w, float h, float rx, float ry, DWORD col, float gain, float bias)   // rx, ry = direction of reading
{
    if ((rx > 0 && (x > edgeR || x + w < edgeL - 4)) || !room()) return; const DWORD col2 = rx > 0 ? edge(col, x + w) : col; if (rx > 0) col = edge(col, x);
    put(x, y, u0, v0, col, gain, bias); put(x + rx * w, y + ry * w, u1, v0, col2, gain, bias);
    put(x + rx * w - ry * h, y + ry * w + rx * h, u1, v1, col2, gain, bias); put(x - ry * h, y + rx * h, u0, v1, col, gain, bias);
}
// x, y = baseline start. halo = opacity of the soft dark edge that keeps text readable over a bright planet without a panel.
static void text(int face, float size, float x, float y, const char* t, DWORD rgb, float a, float halo, bool up = false)
{
    if (a * dim < .004f) return; const float rx = up ? 0.0f : 1.0f, ry = up ? -1.0f : 0.0f; int n; letters::lay(face, t, n);
    for (int pass = halo > 0 ? 0 : 1; pass < 2; pass++)
    {
        const DWORD col = pass ? shade(rgb, a) : shade(kPlate, a * halo);
        for (int i = 0; i < n; i++) { const letters::Spot& g = letters::spot[i]; const float l = g.x * size, d = g.y * size; cell(g.u0, g.v0, g.u1, g.v1, x + rx * l - ry * d, y + ry * l + rx * d, g.w * size, g.h * size, rx, ry, col, pass ? g.gain * size : 2.6f, pass ? .5f : 1.3f); }
    }
}
static void flat(P2 a, P2 b, P2 c, P2 d, DWORD ca, DWORD cb, DWORD cc, DWORD cd)
{
    if (!room()) return; const float u = (glyph[SOLID].x + 4) / atlasW, v = (glyph[SOLID].y + 4) / atlasH;
    put(a.x, a.y, u, v, ca, 0, 1); put(b.x, b.y, u, v, cb, 0, 1); put(c.x, c.y, u, v, cc, 0, 1); put(d.x, d.y, u, v, cd, 0, 1);
}
static P2 normal(P2 a, P2 b) { const float x = b.x - a.x, y = b.y - a.y, l = sqrtf(x * x + y * y); const P2 n = { l > 0 ? y / l : 0, l > 0 ? -x / l : 0 }; return n; }
static P2 mitre(P2 m, P2 n) { const float k = 1 / max(.3f, 1 + m.x * n.x + m.y * n.y); const P2 r = { (m.x + n.x) * k, (m.y + n.y) * k }; return r; }
static P2 at(P2 p, P2 n, float d) { const P2 r = { p.x + n.x * d, p.y + n.y * d }; return r; }
// Convex shape, clockwise on screen, one pixel of smoothing on every edge whose bit is not set in "open". a[i] is the opacity at each corner.
static void shape(const P2* p, const DWORD* col, int n, UINT open)
{
    P2 in[12], ex[12];
    for (int i = 0; i < n; i++)
    {
        const int h = (i + n - 1) % n; const P2 a = normal(p[h], p[i]), b = normal(p[i], p[(i + 1) % n]); const bool ha = !(open >> h & 1), hb = !(open >> i & 1);
        const P2 none = { 0, 0 }, m = ha && hb ? mitre(a, b) : ha ? a : hb ? b : none; in[i] = at(p[i], m, -.5f); ex[i] = at(p[i], m, .5f);
    }
    for (int i = 1; i + 1 < n; i += 2) { const int k = min(i + 2, n - 1); flat(in[0], in[i], in[i + 1], in[k], col[0], col[i], col[i + 1], col[k]); }
    for (int i = 0; i < n; i++) if (!(open >> i & 1)) { const int j = (i + 1) % n; flat(ex[i], ex[j], in[j], in[i], col[i] & 0xffffff, col[j] & 0xffffff, col[j], col[i]); }
}
static void line(const P2* p, int n, float w, DWORD col)
{
    const float core = max(w * .5f - .5f, 0.0f), edge = w * .5f + .5f; const DWORD none = col & 0xffffff; P2 prev = { 0, 0 };
    for (int i = 0; i < n; i++)
    {
        const P2 m = !i ? normal(p[0], p[1]) : i == n - 1 ? normal(p[n - 2], p[n - 1]) : mitre(normal(p[i - 1], p[i]), normal(p[i], p[i + 1]));
        if (i) { const P2 a = p[i - 1], b = p[i]; flat(at(a, prev, core), at(b, m, core), at(b, m, -core), at(a, prev, -core), col, col, col, col); flat(at(a, prev, edge), at(b, m, edge), at(b, m, core), at(a, prev, core), none, none, col, col); flat(at(a, prev, -core), at(b, m, -core), at(b, m, -edge), at(a, prev, -edge), col, col, none, none); }
        prev = m;
    }
}
// The list plate: cut lower left corner, solid up to knee, then fading out to the right.
static void plate(float x, float y, float w, float h, float cut, float knee, DWORD rgb, float a)
{
    if (a * dim < .004f || w <= 1) return; const DWORD c = shade(rgb, a), z = rgb; const float m = x + w * knee; cut = min(cut, w * knee);
    const P2 l[5] = { { x, y }, { m, y }, { m, y + h }, { x + cut, y + h }, { x, y + h - cut } }, sq[4] = { { x, y }, { m, y }, { m, y + h }, { x, y + h } }; const DWORD lc[5] = { c, c, c, c, c };
    const UINT end = knee < 1 ? 2u : 0u; if (cut > 0) shape(l, lc, 5, end); else shape(sq, lc, 4, end);
    if (knee < 1) { const P2 r[4] = { { m, y }, { x + w, y }, { x + w, y + h }, { m, y + h } }; const DWORD rc[4] = { c, z, z, c }; shape(r, rc, 4, 10); }
}
static void button(float x, float y, const char* t, DWORD rgb, float a)
{
    const Glyph& g = glyph[RING]; const float w = g.w * .5f; const DWORD col = shade(rgb, a);
    cell(g.x / atlasW, g.y / atlasH, (g.x + g.w) / atlasW, (g.y + g.h) / atlasH, x - w * .5f, y - w * .5f, w, w, 1, 0, col, atlasSpread, .5f); text(SEMI, 18, x - width(SEMI, 18, t) * .5f, y + 6.4f, t, rgb, a, 0);
}

// ---- the blade edges. m = -1 mirrors for the right-hand stack; coordinates are the prototype's, relative to (x, 96)
static P2 rp(float x, float m, float px, float py) { const P2 r = { x + m * px, 96 + py }; return r; }
static int curve(P2* o, int n, float x, float m, float x0, float y0, float x1, float y1, float x2, float y2)   // quadratic, start point excluded
{
    for (int i = 1; i <= 5; i++) { const float t = i * .2f, u = 1 - t; o[n++] = rp(x, m, u * u * x0 + 2 * u * t * x1 + t * t * x2, u * u * y0 + 2 * u * t * y1 + t * t * y2); } return n;
}
static void rail(int k, float x, float m, float open, float a, float reach)
{
    P2 p[20]; int n; const float park = (1 - open) * a;
    if (park > .01f)
    {
        P2 b[10] = { rp(x, m, -8, 92), rp(x, m, 15, 92) }; n = curve(b, 2, x, m, 15, 92, 19, 231, 15, 362); b[n++] = rp(x, m, -8, 362); DWORD c[10]; for (int i = 0; i < n; i++) c[i] = shade(kPlate, .66f * park);
        if (m < 0) for (int i = 0; i < n / 2; i++) { const P2 t = b[i]; b[i] = b[n - 1 - i]; b[n - 1 - i] = t; }
        shape(b, c, n, 0);
        p[0] = rp(x, m, 0, 0); n = curve(p, 1, x, m, 0, 0, 5, 42, 7, 84); p[n++] = rp(x, m, 15, 92); n = curve(p, n, x, m, 15, 92, 19, 231, 15, 362); p[n++] = rp(x, m, 7, 370); n = curve(p, n, x, m, 7, 370, 5, 449, 0, 528);
        line(p, n, 5, shade(kPlate, .30f * park)); line(p, n, 1.5f, shade(kText, .55f * park));   // dark underlay first, or the hairline drowns in a bright planet
    }
    if (open * a > .01f)
    {
        const DWORD hue = shade(kHue[k], open * a), hair = shade(kHue[k], .55f * open * a);
        p[0] = rp(x, m, 0, 0); n = curve(p, 1, x, m, 0, 0, 5, 42, 7, 84); p[n++] = rp(x, m, 15, 92); p[n++] = rp(x, m, 15, 150); line(p, n, 2, hue);
        p[0] = rp(x, m, 15, 470); p[1] = rp(x, m, 15, 500); p[2] = rp(x, m, 7, 508); n = curve(p, 3, x, m, 7, 508, 5, 516, 0, 528); line(p, n, 2, hue);
        const P2 k0[3] = { rp(x, m, 7, 84), rp(x, m, 15, 92), rp(x, m, 15, 110) }, k1[3] = { rp(x, m, 15, 486), rp(x, m, 15, 500), rp(x, m, 7, 508) }; line(k0, 3, 3.4f, hue); line(k1, 3, 3.4f, hue);
        if (reach > 150) { const P2 r[2] = { rp(x, m, 15, 150), rp(x, m, 15, reach) }; line(r, 2, 2, hair); }   // the rail follows the selection down
    }
}

// ---- longer text
// One line in a given space. Too long: cut with an ellipsis, or, with time >= 0 (seconds since it was chosen), slowly read past from its start to its end.
static void say(int face, float size, float x, float y, const char* t, DWORD rgb, float a, float halo, float room, float time = -1)
{
    const float over = width(face, size, t) - room; if (over <= 0) { text(face, size, x, y, t, rgb, a, halo); return; }
    if (time < 0)
    {
        char s[260]; text(face, size, x, y, letters::shortened(face, size, t, room, s, sizeof s), rgb, a, halo); return;
    }
    const float go = over / 38, all = 1.4f + go + 1.8f + .3f, k = fmodf(time, all), gone = over * sat((k - 1.4f) / go), off = letters::rightToLeft(t) ? over - gone : gone, blink = min(time < all ? 1.0f : sat(k / .3f), sat((all - k) / .3f));
    edgeL = off > 0 ? x : -1e6f; edgeR = off < over ? x + room : 1e6f; text(face, size, x - off, y, t, rgb, a * blink, halo); edgeL = -1e6f; edgeR = 1e6f;
}
struct Lines { char s[10][128]; int n; };
static void wrap(Lines& o, int face, float size, const char* t, float room, int most)    // breaks at spaces
{
    for (o.n = 0; *t && o.n < most; o.n++)
    {
        while (*t == ' ') t++; const char* nl = strchr(t, '\n'); int n = letters::fit(t, min(fitting(face, size, t, room), 124)); const bool last = o.n == most - 1; if (nl && nl - t <= n) n = (int)(nl - t);
        else if (t[n] && last) { n = letters::fit(t, max(0, n - 1)); while (n && t[n - 1] == ' ') n--; memcpy(o.s[o.n], t, n); letters::dots(o.s[o.n], n, sizeof o.s[o.n]); o.n++; return; }
        else if (t[n]) { int k = n; while (k > 0 && t[k] != ' ') k--; if (k) n = k; } const char* one = t; letters::next(one); n = max(n, nl == t ? 0 : (int)(one - t)); memcpy(o.s[o.n], t, n); o.s[o.n][n] = 0; t += n; if (*t == '\n') t++;
    }
}

// ---- pictures: a few places of 64 x 64 in one texture, filled one per frame with what is on screen
static const PicturePlace* findPlace(short code) { for (int i = 0; i < PLACES; i++) if (place_[i].code == code) return &place_[i]; return NULL; }
static void picture(short code, const char* name, float x, float y, float size, float a) // one see-through step brings it in over the stand-in: a dark tile with the first letter
{
    float shown = 0; const PicturePlace* p = code >= 0 ? findPlace(code) : NULL;
    if (p) { PicturePlace& q = place_[p - place_]; q.last = tick; shown = q.a = min(1.0f, q.a + q.gain); q.gain = 0; } else if (code >= 0 && wanted < 0) wanted = code;
    if (shown < 1)
    {
        const P2 q[4] = { { x, y }, { x + size, y }, { x + size, y + size }, { x, y + size } }; const DWORD top = shade(mix(kPlate, kHue[s.tab], .42f), a * (1 - shown)), low = shade(mix(kPlate, kHue[s.tab], .20f), a * (1 - shown)); flat(q[0], q[1], q[2], q[3], top, top, low, low);
        while (*name && !((BYTE)*name > 127 || isalnum((BYTE)*name))) name++; char c[8] = ""; const char* one = name; letters::next(one); memcpy(c, name, one - name); if (*name) text(SEMI, size * .56f, x + size * .5f - width(SEMI, size * .56f, c) * .5f, y + size * .70f, c, kPale[s.tab], .8f * a * (1 - shown), 0);
    }
    if (shown > 0 && room())
    {
        const int k = (int)(p - place_); const float u = (float)(k % 8 * 64), v = (float)(k / 8 * 64), n = 1.0f / 512; const DWORD c = shade(0xffffff, a * shown); const float e = .5f;
        put(x, y, (u + e) * n, (v + e) * n, c, 0, 2); put(x + size, y, (u + 64 - e) * n, (v + e) * n, c, 0, 2); put(x + size, y + size, (u + 64 - e) * n, (v + 64 - e) * n, c, 0, 2); put(x, y + size, (u + e) * n, (v + 64 - e) * n, c, 0, 2);
    }
}
static void bringPicture()                                                               // at most one a frame; a place is free once no picture on its way to the screen uses it
{
    const short code = wanted; wanted = -1; if (code < 0) return; shell::Image& m = shell::images[code & 1023]; if (m.state != 2 || m.turn != code >> 10) return; __lwsync();
    int best = -1; for (int i = 0; i < PLACES; i++) if ((place_[i].code < 0 || tick - place_[i].last > 5) && (best < 0 || place_[i].last < place_[best].last)) best = i; if (best < 0) return;
    D3DLOCKED_RECT r; if (FAILED(sheet->LockRect(0, &r, NULL, D3DLOCK_NOOVERWRITE))) return; for (int y = 0; y < 64; y++) XMemCpyStreaming_WriteCombined((BYTE*)r.pBits + (best / 8 * 64 + y) * r.Pitch + best % 8 * 256, m.pixels + y * 64, 256); sheet->UnlockRect(0);
    PicturePlace& q = place_[best]; __lwsync(); q.code = m.state == 2 && m.turn == code >> 10 ? code : -1; q.last = tick; q.a = q.gain = 0; m.used = shell::clock;
}

// ---- the list
static const float kY0 = 176, kRow = 46, kBig = 70, kList = 212, kRoom = 338;
static float rowY(int i) { return kY0 + (i - s.scroll) * kRow + (kBig - kRow) * sat(i - s.at); }
static float barTop() { return kY0 + max(0.0f, min(s.at - s.scroll, ROWS - 1.0f)) * kRow; }
static void toggle(float x, float y, bool on, DWORD ink, DWORD lamp, float a, float back)            // a small switch: the block sits right and glows when on, left and hollow when off
{
    const P2 q[6] = { { x + 4, y }, { x + 34, y }, { x + 34, y + 12 }, { x + 30, y + 16 }, { x, y + 16 }, { x, y + 4 } }; const DWORD c = shade(ink, .85f * a), g = shade(kPlate, back * a), gs[6] = { g, g, g, g, g, g }; if (back > 0) shape(q, gs, 6, 0); P2 l[7]; memcpy(l, q, sizeof q); l[6] = q[0]; line(l, 7, 1.5f, c);
    const float k = on ? x + 18 : x + 4; const P2 b[4] = { { k, y + 4 }, { k + 12, y + 4 }, { k + 12, y + 12 }, { k, y + 12 } }; if (on) { const DWORD f = shade(lamp, a), fs_[4] = { f, f, f, f }; shape(b, fs_, 4, 0); } else { P2 o[5]; memcpy(o, b, sizeof b); o[4] = b[0]; line(o, 5, 1.5f, c); }
}
static void chevron(float x, float y, float up, float a) { const P2 p[3] = { { x - 6, y + 2.5f * up }, { x, y - 2.5f * up }, { x + 6, y + 2.5f * up } }; line(p, 3, 4, shade(kPlate, .6f * a)); line(p, 3, 2, shade(kBright, a)); }

static void list(int t, const Page& p, float a0, float shift, float alone, float time)
{
    const int n = p.count, sel = n ? shell::chosen[t][p.depth] : -1; const Row* r = p.rows;
    if (p.state == shell::LOADING)                                                       // nothing for a moment, then the empty places of the first rows, breathing slowly
    {
        const float a = a0 * ease(sat((s.wait - .35f) / .5f)) * (.72f + .28f * cosf((s.wait - .35f) * 2.4f)); static const float k[3] = { .70f, .42f, .20f };
        for (int i = 0; i < 3; i++) plate(kList + shift, kY0 + i * kRow, 380, 42, 12, .55f, kPlate, k[i] * a); text(MEDIUM, 24, kList + shift + 18, kY0 + 29, "Loading", kText, .75f * a, .40f); return;
    }
    if (!n)                                                                              // empty or failed: one plate with the reason; a failure is marked red on the edge
    {
        const float a = a0 * ease(sat(s.intro / .24f)); if (a < .004f) return; const bool bad = p.state == shell::FAILED; Lines l; wrap(l, MEDIUM, 22, p.note[0] ? p.note : bad ? "This could not be loaded" : "Nothing here yet", kRoom, 6);
        plate(kList + shift, kY0, 380, 22 + l.n * 28.0f, 12, .72f, kPlate, .74f * a); if (bad) { const P2 q[2] = { { kList + shift + 1, kY0 }, { kList + shift + 1, kY0 + 10 + l.n * 28.0f } }; line(q, 2, 3, shade(0xD8323A, a)); }
        for (int i = 0; i < l.n; i++) text(MEDIUM, 22, kList + shift + 18, kY0 + 30 + i * 28, l.s[i], kText, a, .40f); return;
    }
    for (int i = max(0, (int)s.scroll - 1); i < min(n, (int)s.scroll + ROWS + 2); i++)
    {
        const float k = i - s.scroll, in = ease(sat((s.intro - max(0.0f, min(k, 6.0f)) * .035f) / .24f)), a = in * a0 * (1 - alone) * sat(1 + 2 * k) * sat(1 - 2 * (k - (ROWS - 1))); if (i == sel || a < .004f) continue;
        const float x = kList + shift - (1 - in) * 14 - alone * 10, y = rowY(i); const WORD fl = r[i].flags;
        if (fl & shell::HEADER) { const float w = min(width(SEMI, 18, r[i].name), kRoom); say(SEMI, 18, x + 2, y + 32, r[i].name, mix(kHue[t], 0xffffff, .55f), a, .7f, kRoom); const P2 q[2] = { { x + 14 + w, y + 27 }, { x + 320, y + 27 } }; if (w < 290) { const DWORD c = shade(kHue[t], .5f * a), z = kHue[t]; flat(q[0], q[1], at(q[1], normal(q[0], q[1]), -1.5f), at(q[0], normal(q[0], q[1]), -1.5f), c, z, z, c); } continue; }
        const float off = fl & shell::DIM ? .55f : 1.0f, pic = p.pictures ? 38.0f : 0.0f, sw = fl & shell::TOGGLE ? 50.0f : 0.0f;
        plate(x, y, 380, 42, 12, .55f, kPlate, .70f * a); if (p.pictures) picture(r[i].image, r[i].name, x + 12, y + 5, 32, a * off);
        say(MEDIUM, 24, x + 18 + pic, y + 29, r[i].name, kText, a * off, .40f, kRoom - pic - sw); if (sw > 0) toggle(x + 322, y + 13, (fl & shell::ON) != 0, kText, kHue[t], a * off, .75f);
    }
    if (n > ROWS) { const float a = .8f * a0 * (1 - alone) * sat((s.intro - .2f) / .25f); chevron(kList + shift + 24, kY0 - 9, 1, a * sat(s.scroll)); chevron(kList + shift + 24, kY0 + ROWS * kRow + kBig - kRow + 8, -1, a * sat(n - ROWS - s.scroll)); }
    if (r[sel].flags & shell::HEADER) return;
    {
        const Row& c = r[sel]; const bool dead = (c.flags & shell::DIM) != 0; const float in = ease(sat(s.intro / .20f)), a = in * a0, x = kList + shift + s.nudge - (1 - in) * 14 + 5 * s.flash, y = barTop(), warm = sat(s.hold * 4 - .6f), pic = p.pictures ? 56.0f : 0.0f, sw = c.flags & shell::TOGGLE ? 54.0f : 0.0f;
        const DWORD pale = mix(dead ? mix(kPale[t], 0x7D857F, .5f) : kPale[t], 0xffffff, s.flash); const P2 w[4] = { { kList - 17, y + 6 }, { kList - 17, y + 26 }, { x - 9, y + 34 }, { x, y + 34 } }; if (a < .01f) return;
        line(w, 4, 2, shade(kHue[t], a)); plate(x, y, 380, 66, 12, .88f, pale, .96f * a);
        const float sweep = ease(s.sweep); if (sweep > 0) plate(x, y, 380 * sweep, 66, 12, .88f, kHue[t], a * sat(s.sweep * 6) * (s.sweep < 1 ? .85f : .76f + .09f * cosf(time * 3)));   // the bar fills while the console works on it, then breathes
        if (s.hold > 0) plate(x, y, 380 * s.hold, 66, 12, s.hold < 1 ? 1.0f : .88f, kRed, a);
        if (p.pictures) picture(c.image, c.name, x + 12, y + 9, 48, a); const float up = c.detail[0] ? 31.0f : 42.0f;
        say(SEMI, max(25.0f, min(28.0f, 27.9f * (kRoom - pic - sw) / max(1.0f, width(SEMI, 28, c.name)))), x + 18 + pic, y + up, c.name, mix(kInk, 0xffffff, warm), a, 0, kRoom - pic - sw, s.still); say(SEMI, 19, x + 18 + pic, y + 55, c.detail, mix(0x2A322C, 0xffffff, warm), a, 0, kRoom - pic - sw, s.still);
        if (sw > 0) toggle(x + 304, y + 25, (c.flags & shell::ON) != 0, kInk, mix(kHue[t], 0, .45f), a, 0);
    }
}

// ---- music: a small player at the top of every page, and the page "Now playing". One picture belongs to both and travels between them.
static struct
{
    media_music::Face f, was; LONG serial; float on, grow, swap, wide, still, bump[2], loud, turn, focusX; int side, focus, page;   // was: the song before, its name fades out first. on: there is music; grow: 0 small player, 1 the page
    struct { bool has; float k; } half[2]; int live, row; float mix;                     // what the two places of the texture hold; k = share of the place that is picture. row: how far the next one is copied
} mu;
static const float kCoverX = 212, kCoverY = 176, kCover = 300, kWire = 500, kEnd = 1064, kMiniY = 36, kMini = 56;

static void bringCover(float dt)                                                         // a few rows a frame into the hidden place, then the two trade places
{
    mu.mix = min(1.0f, mu.mix + dt / .3f); if (media_cover::state != 1 || mu.mix < 1) return; __lwsync(); const media_image::Picture& p = media_cover::result; const int to = 1 - mu.live;
    if (p.px)
    {
        D3DLOCKED_RECT r; if (FAILED(covers->LockRect(0, &r, NULL, D3DLOCK_NOOVERWRITE))) return; __declspec(align(128)) static DWORD line[COVER]; const int end = min(mu.row + 56, (int)COVER);
        for (int y = mu.row; y < end; y++) { memcpy(line, p.px + min(y, p.h - 1) * p.w, p.w * 4); for (int x = p.w; x < COVER; x++) line[x] = line[p.w - 1]; XMemCpyStreaming_WriteCombined((BYTE*)r.pBits + y * r.Pitch + to * COVER * 4, line, sizeof line); }
        if (end == COVER) for (int y = 0; y < media_cover::TINY; y++) XMemCpyStreaming_WriteCombined((BYTE*)r.pBits + (COVER + y) * r.Pitch + to * COVER * 4, media_cover::tiny + y * media_cover::TINY, media_cover::TINY * 4);
        covers->UnlockRect(0); mu.row = end; if (end < COVER) return;
    }
    mu.half[to].has = p.px != NULL; mu.half[to].k = p.px ? (float)p.w / COVER : 1; mu.row = 0; mu.live = to; mu.mix = 0; __lwsync(); media_cover::state = 2;
}
static void note(float x, float y, float z, DWORD c)                                     // stands in for a missing picture
{
    P2 h[10]; DWORD k[10]; for (int i = 0; i < 10; i++) { const float w = i * .6283185f, u = cosf(w) * .15f, v = sinf(w) * .105f; const P2 q = { x + z * (-.09f + u * .94f + v * .34f), y + z * (.25f - u * .34f + v * .94f) }; h[i] = q; k[i] = c; } shape(h, k, 10, 0);
    const P2 l[4] = { { x + z * .045f, y + z * .23f }, { x + z * .045f, y - z * .34f }, { x + z * .20f, y - z * .20f }, { x + z * .19f, y - z * .03f } }; line(l, 4, max(1.5f, z * .035f), c);
}
static void coverAt(int which, float x, float y, float z, float cut, float a)            // the picture of one place, or its stand-in; the lower left corner is cut as on the plates
{
    if (a * dim < .004f) return;
    if (!mu.half[which].has)
    {
        const P2 q[5] = { { x, y }, { x + z, y }, { x + z, y + z }, { x + cut, y + z }, { x, y + z - cut } }; const DWORD top = shade(mix(kPlate, kHue[s.tab], .50f), a), low = shade(mix(kPlate, kHue[s.tab], .16f), a), c[5] = { top, top, low, low, low }; shape(q, c, 5, 0); note(x + z * .5f, y + z * .5f, z * .8f, shade(kPale[s.tab], .75f * a)); return;
    }
    if (used + 8 > MAX_VERTS) return; used += 8; const bool small_ = z * outH / H < 130; const float side = small_ ? (float)media_cover::TINY : COVER * mu.half[which].k, u0 = 2 + (which * COVER + .5f) / (2 * COVER), v0 = ((small_ ? COVER : 0) + .5f) / (COVER + media_cover::TINY), du = (side - 1) / (2 * COVER) / z, dv = (side - 1) / (COVER + media_cover::TINY) / z; const DWORD c = shade(0xffffff, a); const float m = z - cut;
    #define AT(px, py) put(x + (px), y + (py), u0 + (px) * du, v0 + (py) * dv, c, 0, 2)
    AT(0, 0); AT(z, 0); AT(z, m); AT(0, m); AT(0, m); AT(z, m); AT(z, z); AT(cut, z);
    #undef AT
}
static void cover(float x, float y, float z, float cut, float a, float frame)
{
    if (mu.mix < 1) coverAt(1 - mu.live, x, y, z, cut, a); coverAt(mu.live, x, y, z, cut, a * (mu.mix < 1 ? ease(mu.mix) : 1));
    const P2 q[6] = { { x, y }, { x + z, y }, { x + z, y + z }, { x + cut, y + z }, { x, y + z - cut }, { x, y } }; line(q, 6, 1.5f, shade(mix(kHue[s.tab], 0xffffff, .35f), frame * a));
}
enum Mark { GO, HALT, AHEAD, BEHIND, MIXED, ROUND, END };
enum { SHUFFLE_, STOP_, BEFORE_, PLAY_, AFTER_, REPEAT_, BUTTONS };                       // the places of the player's row, from the left
static void mark(Mark m, float x, float y, float z, DWORD c)                             // the signs of a player, drawn, z = height
{
    const DWORD c4[4] = { c, c, c, c }; const float h = z * .5f, w = max(1.8f, z * .11f);
    if (m == GO) { const P2 q[3] = { { x - h * .75f, y - h }, { x + h, y }, { x - h * .75f, y + h } }; shape(q, c4, 3, 0); }
    else if (m == END) { const P2 q[4] = { { x - h, y - h }, { x + h, y - h }, { x + h, y + h }, { x - h, y + h } }; shape(q, c4, 4, 0); }
    else if (m == HALT) for (int i = 0; i < 2; i++) { const float l = x + (i ? h * .22f : -h * .78f); const P2 q[4] = { { l, y - h }, { l + h * .56f, y - h }, { l + h * .56f, y + h }, { l, y + h } }; shape(q, c4, 4, 0); }
    else if (m == AHEAD || m == BEHIND)
    {
        const float d = m == AHEAD ? 1.0f : -1.0f; const P2 t[3] = { { x - d * h * .9f, y - h }, { x + d * h * .55f, y }, { x - d * h * .9f, y + h } }, r[3] = { t[2], t[1], t[0] }; shape(d > 0 ? t : r, c4, 3, 0);
        const float l = d > 0 ? x + h * .62f : x - h * .92f; const P2 b[4] = { { l, y - h }, { l + h * .3f, y - h }, { l + h * .3f, y + h }, { l, y + h } }; shape(b, c4, 4, 0);
    }
    else if (m == MIXED) for (int i = 0; i < 2; i++) { const float v = (i ? -1 : 1) * h * .55f; const P2 l[4] = { { x - h * 1.1f, y - v }, { x - h * .5f, y - v }, { x + h * .35f, y + v }, { x + h * .95f, y + v } }, e[3] = { { x + h * .7f, y + v - h * .42f }, { x + h * 1.12f, y + v }, { x + h * .7f, y + v + h * .42f } }; line(l, 4, w, c); line(e, 3, w, c); }
    else for (int i = 0; i < 2; i++) { const float d = i ? -1.0f : 1.0f; const P2 l[3] = { { x - d * h * 1.05f, y + d * h * .15f }, { x - d * h * 1.05f, y - d * h * .6f }, { x + d * h * .7f, y - d * h * .6f } }, e[3] = { { x + d * h * .45f, y - d * h * 1.0f }, { x + d * h * .85f, y - d * h * .6f }, { x + d * h * .45f, y - d * h * .2f } }; line(l, 3, w, c); line(e, 3, w, c); }
}
static void bar_(float x0, float x1, float y, float h, DWORD c, DWORD c1) { if (x1 <= x0) return; const P2 q[4] = { { x0, y - h * .5f }, { x1, y - h * .5f }, { x1, y + h * .5f }, { x0, y + h * .5f } }; flat(q[0], q[1], q[2], q[3], c, c1, c1, c); }
static void dial(float x, float y, float part, float a)                                  // the volume: three quarters of a circle, the number inside, and which way it still goes
{
    if (a < .004f) return; enum { N = 36 }; const float r = 24 + 2 * mu.turn, from = 2.35619f, all = 4.71239f; const DWORD hue = mix(kHue[s.tab], 0xffffff, .15f + .35f * mu.turn); P2 q[N + 1]; int n = 0;
    for (int i = 0; i <= N; i++) { const float w = from + all * i / N; const P2 k = { x + cosf(w) * r, y + sinf(w) * r }; q[i] = k; } line(q, N + 1, 2, shade(kText, .34f * a));
    for (int i = 0; i <= N; i++) { const float w = from + all * min(part, (float)i / N); const P2 k = { x + cosf(w) * r, y + sinf(w) * r }; q[n++] = k; if ((float)i / N >= part) break; } if (n > 1 && part > .002f) line(q, n, 4, shade(hue, a));
    const float w = from + all * part; const P2 h[2] = { { x + cosf(w) * (r - 6), y + sinf(w) * (r - 6) }, { x + cosf(w) * (r + 4), y + sinf(w) * (r + 4) } }; line(h, 2, 3.5f, shade(kBright, a));
    char c[8]; sprintf_s(c, "%d", media_music::percent()); text(SEMI, 18, x - width(SEMI, 18, c) * .5f, y + 6.5f, c, mix(kText, kBright, mu.turn), a, 0);
    chevron(x + 42, y - 8, 1, a * (settings::now.loud < 20 ? .85f : .25f)); chevron(x + 42, y + 8, -1, a * (settings::now.loud > 0 ? .85f : .25f));
}
static float miniRoom(const media_music::Face& f)                                        // for the words of the small player
{
    const float w = width(MEDIUM, 18, f.artist) + width(MEDIUM, 18, f.album) + (f.artist[0] && f.album[0] ? 22 : 0); return max(120.0f, min(330.0f, max(width(SEMI, 22, f.title), w)));
}
static float miniWide() { return kMini + 14 + miniRoom(mu.f) + 18 + 62 * (1 - s.quiet); }

static void music(int t, float seen, float ask, const Page& p)
{
    if (mu.on < .004f) return; const media_music::Face &f = mu.f, &w = mu.swap < .5f ? mu.was : mu.f; const float words = fabsf(2 * mu.swap - 1), g = ease(mu.grow), on = ease(mu.on) * (1 - .6f * ask); const DWORD now = media_music::place(f); const float part = f.length && f.known ? sat((float)now / f.length) : 0;
    const float W1 = mu.wide, x0 = 640 - W1 * .5f, mini = on * sat(1 - mu.grow * 3), full = on * sat(mu.grow * 2 - 1), press_ = full * seen;
    if (mini > .004f)
    {
        const float b = kMiniY + kMini, x1 = x0 + W1; const DWORD c = shade(kPlate, .76f * mini * lerp(.8f, 1, seen)), cs[6] = { c, c, c, c, c, c }; const P2 q[6] = { { x0, kMiniY }, { x1 - 9, kMiniY }, { x1, kMiniY + 9 }, { x1, b }, { x0 + 9, b }, { x0, b - 9 } }; shape(q, cs, 6, 0);
        const float x = x0 + kMini + 14, room = W1 - kMini - 14 - 18 - 62 * (1 - s.quiet), a = mini * words * lerp(.85f, 1, seen); say(SEMI, 22, x, kMiniY + 24, w.title, kBright, a, .40f, room);
        float aw = width(MEDIUM, 18, w.artist); const float bw = width(MEDIUM, 18, w.album); if (aw + bw + 22 > room && bw > 0) aw = min(aw, max(room * .58f, room - bw - 22)); aw = min(aw, room); say(MEDIUM, 18, x, kMiniY + 45, w.artist, kText, a, .40f, aw + .5f);
        if (w.album[0] && room - aw > 60) { const float l = w.artist[0] ? x + aw + 8 : x - 14; if (w.artist[0]) { const P2 k[2] = { { l + 5, kMiniY + 33 }, { l, kMiniY + 46 } }; line(k, 2, 1.8f, shade(kHue[t], a)); } say(MEDIUM, 18, l + 14, kMiniY + 45, w.album, kText, .78f * a, .40f, x + room - l - 14 + .5f); }
        if (seen > .01f) { const float l = x1 - 62, a2 = mini * seen; const P2 k[8] = { { l + 3, kMiniY + 17 }, { l + 47, kMiniY + 17 }, { l + 50, kMiniY + 20 }, { l + 50, kMiniY + 36 }, { l + 47, kMiniY + 39 }, { l + 3, kMiniY + 39 }, { l, kMiniY + 36 }, { l, kMiniY + 20 } }; P2 o[9]; memcpy(o, k, sizeof k); o[8] = k[0]; line(o, 9, 1.3f, shade(kText, .55f * a2)); text(SEMI, 14, l + 25 - width(SEMI, 14, "START") * .5f, kMiniY + 33, "START", kText, a2, 0); }
        const float l0 = x0 + kMini, l1 = x1; bar_(l0, l1, b - 1.5f, 3, shade(kText, .22f * mini), shade(kText, .22f * mini)); if (part > 0) bar_(l0, lerp(l0, l1, part), b - 1.5f, 3, shade(kHue[t], mini), shade(kHue[t], mini));
    }
    const float cx = lerp(x0, kCoverX, g), cy = lerp(kMiniY, kCoverY, g), cz = lerp(kMini, kCover, g), cut = lerp(9, 22, g);
    if (full > .004f)
    {
        // the words, on a plate that leaves the picture and fades into the scene
        const float down = f.next[0] ? 0.0f : 14.0f; plate(kCoverX + kCover, 320, 572, 156, 0, .40f, kPlate, .74f * full); const float x = 536, room = 510, a = full * words, size = max(30.0f, min(42.0f, 41.5f * room / max(1.0f, width(SEMI, 42, w.title))));
        say(SEMI, size, x, 368 + down, w.title, kBright, a, .55f, room, mu.still); say(MEDIUM, 26, x, 401 + down, w.artist[0] ? w.artist : "Unknown artist", mix(kPale[t], 0xffffff, .25f), a, .55f, room); say(MEDIUM, 20, x, 428 + down, w.album, kText, .9f * a, .55f, room);
        if (w.next[0]) { const P2 q[2] = { { x, 441 }, { x + 24, 441 } }; line(q, 2, 1.5f, shade(kHue[t], a)); text(SEMI, 18, x, 464, "Next", mix(kHue[t], 0xffffff, .35f), a, .55f); say(MEDIUM, 18, x + 46, 464, w.next, kText, .9f * a, .55f, room - 46); }
        // the wire: it leaves the rail, passes under the picture and is as long as the song
        plate(204, 482, 890, 92, 0, .82f, kPlate, .74f * full); const P2 v[4] = { { 195, kWire - 12 }, { 195, kWire - 8 }, { 203, kWire }, { kCoverX, kWire } }; line(v, 4, 2, shade(kHue[t], full * seen));
        const float end = lerp(kCoverX, kEnd, sat(mu.grow * 2 - 1)); bar_(kCoverX, end, kWire, 2, shade(kText, .34f * full), shade(kText, .34f * full)); const float head = min(lerp(kCoverX, kEnd, part), end); if (f.known && f.length) { bar_(kCoverX, head, kWire, 6, shade(kHue[t], full), shade(mix(kHue[t], 0xffffff, .3f), full)); bar_(head - 2.5f, head + 2.5f, kWire, 20, shade(kBright, full), shade(kBright, full)); }
        char c[24]; if (f.known) media_files::timeText(c, sizeof c, now / 1000); else strcpy_s(c, "-:--"); text(SEMI, 26, 216, 537, c, f.known ? kBright : kText, full, .40f);   // -:--: it already played when Jupiter started, and the console does not tell where it is
        if (f.length) { media_files::timeText(c, sizeof c, f.length / 1000); text(MEDIUM, 22, kEnd - width(MEDIUM, 22, c), 535, c, kText, full, .40f); }
        const float m = 638, y = 541, fx = m + (mu.focusX - PLAY_) * 78;                         // the button in use lies on a bright plate, as the chosen row of a list does
        plate(fx - 31, y - 23, 62, 46, 9, 1.0f, mix(kPale[t], 0xffffff, s.flash), .96f * press_); float lit[BUTTONS]; for (int i = 0; i < BUTTONS; i++) lit[i] = sat(1.4f - fabsf(mu.focusX - i) * 2);
        #define ON_PLATE(i, rgb, a) shade(mix(rgb, kInk, lit[i]), lerp(a, 1, lit[i]) * press_)
        const DWORD onHue = mix(kHue[t], 0xffffff, .25f);
        for (int i = 0; i < 2; i++) { const bool is = i ? f.repeat : f.shuffle; const int at = i ? REPEAT_ : SHUFFLE_; const float k = m + (at - PLAY_) * 78; const DWORD c1 = shade(mix(is ? onHue : kText, kInk, lit[at]), (is ? 1.0f : lerp(.42f, .55f, lit[at])) * press_); mark(i ? ROUND : MIXED, k, y - (is ? 2 : 0), i ? 19.0f : 17.0f, c1); if (is) bar_(k - 10, k + 10, y + 16, 3, c1, c1); }
        for (int i = 0; i < 2; i++) mark(i ? AHEAD : BEHIND, m + (i ? 78 : -78) + (i ? 5 : -5) * mu.bump[i], y, 20, ON_PLATE(i ? AFTER_ : BEFORE_, mix(kText, 0xffffff, mu.bump[i]), 1.0f)); mark(f.playing ? HALT : GO, m + (f.playing ? 0 : 2), y, 30, ON_PLATE(PLAY_, kBright, 1.0f)); mark(END, m + (STOP_ - PLAY_) * 78, y, 17, ON_PLATE(STOP_, kText, 1.0f));
        #undef ON_PLATE
        dial(925, y, mu.loud, press_);
    }
    cover(cx, cy, cz, cut, on, lerp(.25f, .7f, g)); if (!f.playing && mini > .004f) { const P2 q[5] = { { cx, cy }, { cx + cz, cy }, { cx + cz, cy + cz }, { cx + cut, cy + cz }, { cx, cy + cz - cut } }; const DWORD k = shade(kPlate, .55f * mini), ks[5] = { k, k, k, k, k }; shape(q, ks, 5, 0); mark(HALT, cx + cz * .5f, cy + cz * .5f, 20, shade(kBright, mini)); }
}
static void musicStep(const Frame& f, const Page& top, bool leaving, bool asked, bool hidden)   // every frame, before build
{
    if (mu.serial != media_music::serial)
    {
        static media_music::Face n; EnterCriticalSection(&media_music::faceDoor); mu.serial = media_music::serial; n = media_music::face; LeaveCriticalSection(&media_music::faceDoor);
        if (!n.loaded) { mu.f.loaded = mu.f.playing = false; } else { const bool other = strcmp(n.title, mu.f.title) || strcmp(n.artist, mu.f.artist) || strcmp(n.album, mu.f.album); if (mu.on <= 0) { mu.was = n; mu.swap = 1; mu.still = 0; } else if (other) { if (mu.swap >= .5f) mu.was = mu.f; mu.swap = 0; mu.still = 0; } mu.f = n; if (mu.on <= 0) mu.wide = miniWide(); }
    }
    const float dt = f.dt; mu.on = toward(mu.on, mu.f.loaded && !hidden ? 1.0f : 0.0f, dt / .35f); mu.grow = toward(mu.grow, top.player && !leaving && !asked && mu.f.loaded ? 1.0f : 0.0f, dt / .42f); mu.swap = min(1.0f, mu.swap + dt / .30f); mu.still += dt; mu.turn = toward(mu.turn, 0, dt / .6f); if (!top.player && mu.grow <= 0) { mu.focus = PLAY_; mu.focusX = PLAY_; } mu.focusX = follow(mu.focusX * 78, mu.focus * 78.0f, dt, 26) / 78; mu.loud = follow(mu.loud * 100, settings::now.loud * 5.0f, dt, 18) * .01f; mu.wide = follow(mu.wide, miniWide(), dt, 14); for (int i = 0; i < 2; i++) mu.bump[i] = toward(mu.bump[i], 0, dt / .3f); bringCover(dt);
}

struct Hint { const char *letter, *word; DWORD rgb; };
static void hints(const Hint* h, int n, float a)                                         // round buttons with what they do, only the ones that do something
{
    if (!n || a < .004f) return; float w[4], all = 0, most = 190; for (int pass = 0; pass < 2; pass++) { all = 0; for (int i = 0; i < n; i++) { w[i] = min(width(MEDIUM, 20, h[i].word), most); all += 21 + w[i] + (i ? 34 : 0); } if (all < 560) break; most = (560 - n * 55.0f) / n; }
    plate(204, 594, max(400.0f, all + 90), 36, 0, all < 200 ? .55f : .78f, kPlate, .70f * a); float x = 228;
    for (int i = 0; i < n; i++) { button(x, 612, h[i].letter, i ? h[i].rgb : mix(h[i].rgb, 0xffffff, s.flash), a); say(MEDIUM, 20, x + 21, 619, h[i].word, kText, a, .40f, w[i] + .5f); x += 21 + w[i] + 34; }
}
static const DWORD kA = 0x9FD36A, kB = 0xE87A66, kX = 0x7DB4E8, kY = 0xE9CC62;
static const char* holdWord(const char* word) { static char o[40]; strcpy_s(o, "Hold to "); int n = 8; for (; *word && n < 38; word++) o[n++] = *word; o[n] = 0; if (!(o[9] >= 'A' && o[9] <= 'Z')) o[8] = (char)tolower((BYTE)o[8]); return o; }

static void titles(int t, float a, float place)                                          // the open page's name; its parent's name rests small above it, and the two trade places on the way in and out
{
    const float e = s.level[t]; const int d0 = max(0, (int)floorf(e) - 1), d1 = min(shell::MAX_DEPTH - 1, (int)ceilf(e));
    for (int d = d0; d <= d1; d++)
    {
        const float k = e - d, up = sat(k), al = k < 0 ? sat(1 + 2 * k) : k > 1 ? 1 - sat((k - 1) * 1.6f) : 1; if (al <= 0) continue;
        const char* name = d ? shell::stack[t][d]->title : kTabs[t]; const float size = lerp(24, 18, up), x = 228 + (k < 0 ? -k * 40 : 0), y = lerp(143, 104, up) - (k > 1 ? (k - 1) * 12 : 0);
        say(SEMI, size, x, y, name, mix(kBright, kText, up), a * al * lerp(1, .8f, up), .7f, lerp(place, 300, up));
    }
}

static void build(const Frame& f)
{
    const int t = s.tab; const Page& p = *shell::stack[t][s.deep]; const float seen = 1 - s.quiet, rel = s.level[t] - s.deep, flow = sat(1 - 2 * fabsf(rel)), whole = s.show * seen, ask = ease(s.ask), alone = ease(sat(s.sweep * 1.5f)), a0 = whole * flow * (1 - ask) * (1 - .55f * s.work);
    ox = 2 * s.drift * sinf(f.time * .5f); oy = 2 * s.drift * sinf(f.time * .71f); dim = 1;
#ifdef TEST_HUD_BACK                                                                     // test builds: flat backdrop, to check contrast
    { const P2 q[4] = { { 0, 0 }, { W, 0 }, { W, H }, { 0, H } }; const DWORD c = 0xff000000u | TEST_HUD_BACK; flat(q[0], q[1], q[2], q[3], c, c, c, c); }
#endif
    const bool some = p.count || s.ask > 0; const float bar = lerp(p.player && mu.grow > 0 ? kWire - 12 - 27 : p.state == shell::LOADING || !p.count ? kY0 : barTop(), s.optionY - 7, ask);
    for (int k = 0; k < WORLDS; k++)                                                     // parked blades hide in a jump, the open edge stays as the anchor
    {
        const float a = lerp(s.show, 1, s.open[k] * .75f * (1 - s.gone)) * seen * (1 - .5f * alone); const float m = k > f.dir->tab ? -1.0f : 1.0f;
        rail(k, s.railX[k], m, s.open[k], a, k == t && s.show > 0 && some && !s.away ? (bar + 27 - 96) * s.show : 0);
        if (s.label[k] > .01f) text(SEMI, 20, s.railX[k] + (m > 0 ? 4 : -4) + 6, 323 + width(SEMI, 20, kTabs[k]) * .5f, kTabs[k], 0xE3E8E0, s.label[k] * s.show * seen * (1 - .5f * alone), .40f, true);
    }
    for (int k = 0; k < 2; k++)
    {
        const float cx = k ? 1196.0f : 180.0f, b = s.bump[k], a = whole * (1 - .5f * alone) * (1 - .6f * ask); const char* l = k ? "RB" : "LB"; const DWORD bg = mix(kPlate, kPale[t], b);
        const P2 q[8] = { { cx - 17, 52 }, { cx + 17, 52 }, { cx + 20, 55 }, { cx + 20, 75 }, { cx + 17, 78 }, { cx - 17, 78 }, { cx - 20, 75 }, { cx - 20, 55 } }; DWORD c[8]; for (int i = 0; i < 8; i++) c[i] = shade(bg, .7f * a);
        if (a > .01f) { shape(q, c, 8, 0); text(MEDIUM, 19, cx - width(MEDIUM, 19, l) * .5f, 71, l, mix(kText, kInk, b), a, 0); }
    }
    {
        const float pos = p.count > COUNTED && s.place[0] ? width(MEDIUM, 18, s.place) : 0; plate(204, 112, 400, 44, 0, .55f, kPlate, .70f * whole * (1 - alone));   // the tab name outlives the list: in a jump it says where you are going
        titles(s.titleTab, s.titleA * seen * (1 - .6f * alone) * (1 - .35f * ask), pos > 0 ? kRoom - 10 - pos : kRoom); if (pos > 0) text(MEDIUM, 18, kList + kRoom + 14 - pos, 142, s.place, kText, .75f * a0 * (1 - alone) * sat((s.intro - .2f) / .25f), .7f);
    }
    if (a0 > .004f && !(p.player && (p.count || mu.f.loaded))) list(t, p, a0, -rel * 56, alone, f.time); music(t, seen, ask, p);

    if (s.ask > .004f)                                                                   // a question takes the list's place: the words, then the two answers as rows
    {
        const float a = ask * whole, x = kList + (1 - ask) * 24; Lines l; wrap(l, MEDIUM, 22, s.askText, kRoom, 9); const float h = 24 + l.n * 28.0f; plate(x, kY0, 400, h, 12, .74f, kPlate, .78f * a);
        for (int i = 0; i < l.n; i++) text(MEDIUM, 22, x + 18, kY0 + 32 + i * 28, l.s[i], kBright, a, .40f); s.askH = h;
        for (int i = 0; i < 2; i++)
        {
            const char* word = i ? s.askNo : s.askYes; const float y = kY0 + h + 8 + i * 50;
            if (i != s.option) { plate(x, y, 380, 42, 12, .55f, kPlate, .70f * a); text(MEDIUM, 24, x + 18, y + 29, word, kText, a, .40f); }
        }
        { const char* word = s.option ? s.askNo : s.askYes; const float y = s.optionY, x2 = x + s.nudge + 5 * s.flash, warm = sat(s.askHold * 4 - .6f); const P2 w[4] = { { kList - 17, y - 1 }, { kList - 17, y + 13 }, { x2 - 9, y + 21 }, { x2, y + 21 } };
          line(w, 4, 2, shade(kHue[t], a)); plate(x2, y - 2, 380, 46, 12, .88f, mix(kPale[t], 0xffffff, s.flash), .96f * a); if (s.askHold > 0) plate(x2, y - 2, 380 * s.askHold, 46, 12, s.askHold < 1 ? 1.0f : .88f, kRed, a); text(SEMI, 26, x2 + 18, y + 30, word, mix(kInk, 0xffffff, warm), a, 0); }
    }
    float foot = 584;
    if (s.work > .004f)                                                                  // work in progress: what, how far, and a thin line
    {
        const float a = ease(s.work) * s.show, x = 228, w = 340; char pc[8]; pc[0] = 0; if (s.part >= 0) sprintf_s(pc, "%d%%", (int)(s.part * 100)); const float pw = width(MEDIUM, 20, pc); foot = 488;
        plate(204, 494, 400, 62, 0, .80f, kPlate, .78f * a); say(MEDIUM, 20, x, 521, s.workText, kBright, a, .40f, w - pw - (pw > 0 ? 14 : 0)); if (pw > 0) text(MEDIUM, 20, x + w - pw, 521, pc, kText, a, .40f);
        const DWORD lo = shade(kText, .28f * a), hi = shade(kHue[t], a), z = kHue[t]; P2 q[4] = { { x, 538 }, { x + w, 538 }, { x + w, 540 }, { x, 540 } }; flat(q[0], q[1], q[2], q[3], lo, lo, lo, lo);
        if (s.part >= 0) { const float e = x + w * s.partSeen; P2 b[4] = { { x, 537 }, { e, 537 }, { e, 541 }, { x, 541 } }; flat(b[0], b[1], b[2], b[3], hi, hi, hi, hi); }
        else { const float c = x + w * (.5f + .5f * sinf(f.time * 1.3f)); for (int i = 0; i < 2; i++) { const float e = i ? min(c + 70, x + w) : max(c - 70, x); const DWORD far_ = shade(z, a * (1 - fabsf(e - c) / 70)); const P2 b[4] = { { c, 537 }, { e, 537 }, { e, 541 }, { c, 541 } }; flat(b[0], b[1], b[2], b[3], hi, far_, far_, hi); } }
    }
    {
        Hint h[4]; int n = 0; float a = whole * (1 - alone); const Row* c = shell::current(t); const char* w;
        if (s.ask > .5f) { const Hint ha = { "A", s.askHoldNeeded && !s.option ? holdWord(s.askYes) : "Choose", kA }, hb = { "B", s.askNo, kB }; h[n++] = ha; h[n++] = hb; a *= sat(s.ask * 2 - 1); }
        else if (s.work > .5f) { const Hint hb = { "B", shell::work.cancel ? "Stopping" : "Stop", kB }; h[n++] = hb; a *= sat(s.work * 2 - 1); }
        else
        {
            a *= sat(1 - 2 * s.ask) * sat(1 - 2 * s.work) * flow; if (p.state != shell::LOADING) a *= sat((s.intro - .2f) / .25f); else a *= sat((s.wait - .35f) / .3f);
            if ((w = shell::label(t, XINPUT_GAMEPAD_A)) != NULL) { if (p.player) { static const char* const k[] = { "Shuffle", "Stop", "Previous", "", "Next", "Repeat" }; w = mu.focus == PLAY_ ? mu.f.playing ? "Pause" : "Play" : k[mu.focus]; } const Hint q = { "A", c && c->flags & shell::HOLD && !(c->flags & shell::PAGE) ? holdWord(w) : w, kA }; h[n++] = q; }
            if ((w = shell::label(t, XINPUT_GAMEPAD_X)) != NULL) { const Hint q = { "X", w, kX }; h[n++] = q; } if ((w = shell::label(t, XINPUT_GAMEPAD_Y)) != NULL) { const Hint q = { "Y", w, kY }; h[n++] = q; }
            if (s.deep) { const Hint q = { "B", "Back", kB }; h[n++] = q; }
        }
        hints(h, n, a);
    }
    if (p.tip[0] && p.state == shell::READY)                                             // something worth knowing about this page; makes way for messages
    {
        const float a = whole * (1 - alone) * flow * sat((s.intro - .3f) / .4f) * sat(1 - 2 * s.toast) * sat(1 - 2 * s.work) * sat(1 - 2 * s.ask);
        if (a > .004f) { Lines l; wrap(l, MEDIUM, 19, p.tip, 340, 3); const float h = 14 + l.n * 24.0f, y = 584 - h; plate(204, y, 400, h, 0, .70f, kPlate, .62f * a); for (int i = 0; i < l.n; i++) text(MEDIUM, 19, 228, y + 23 + i * 24, l.s[i], kText, .85f * a, .40f); }
    }
    if (s.toast > .004f && s.toastText[0])                                               // a short line that comes and goes by itself
    {
        Lines l; wrap(l, MEDIUM, 21, s.toastText, 350, 3); const float a = ease(s.toast), h = 14 + l.n * 26.0f, y = foot - h + (1 - a) * 8; plate(204, y, 400, h, 0, .78f, kPlate, .78f * a); const P2 q[2] = { { 205, y }, { 205, y + h } }; line(q, 2, 2, shade(kHue[t], a));
        for (int i = 0; i < l.n; i++) text(MEDIUM, 21, 228, y + 25 + i * 26, l.s[i], kBright, a, .40f);
    }
    // left alone, or while the console starts something, only the name remains
    const float q = max(s.quiet * s.show * (1 - s.work), s.gone); if (q > .01f && (!p.player || !p.count || s.gone > 0)) { const char* name = s.gone > 0 ? s.going : p.count && !(p.rows[shell::chosen[t][s.deep]].flags & shell::HEADER) ? p.rows[shell::chosen[t][s.deep]].name : s.deep ? p.title : kTabs[t]; plate(204, 560, 400, 52, 0, .55f, kPlate, .42f * q); say(SEMI, 28, 228, 594, name, kBright, .6f * q, .7f, 360); }
}

// ---- behaviour
static WORD direction(const Frame& f)                                                    // from the D-pad or the stick
{
    WORD d = f.held & (XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN); const int limit = s.dir ? 14000 : 18000;   // lower release point, so a stick resting on the edge does not chatter
    if (abs(f.ly) > limit && abs(f.ly) > abs(f.lx)) d |= f.ly > 0 ? XINPUT_GAMEPAD_DPAD_UP : XINPUT_GAMEPAD_DPAD_DOWN;
    return d == (XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN) ? 0 : d;
}
static int stepFrom(const Page& p, int from, int by, bool round)                         // moves over captions; returns "from" when there is nowhere to go
{
    const int n = p.count, d = by < 0 ? -1 : 1; int i = from + by; if (round) i = (i % n + n) % n; else i = max(0, min(n - 1, i));
    for (int k = 0; k < n && p.rows[i].flags & shell::HEADER; k++) { i += d; if (i < 0 || i >= n) { if (!round) break; i = (i + n) % n; } }
    if (i >= 0 && i < n && !(p.rows[i].flags & shell::HEADER)) return i; if (abs(by) < 2) return from;
    for (i = d < 0 ? 0 : n - 1; i != from && i >= 0 && i < n; i -= d) if (!(p.rows[i].flags & shell::HEADER)) return i; return from;   // a page jump that ends on a caption at the end of the list
}
static float glide(float v, float to, float dt) { if (v < to - 8) v = to - 8; if (v > to + 8) v = to + 8; v = to + (v - to) * expf(-dt * 28); return fabsf(v - to) < .002f ? to : v; }

static void update(const Frame& f)
{
    const float dt = f.dt; const Flight& fl = f.dir->fl; heard.move = heard.select = heard.back = heard.ask = false; tick = f.index;
    if (s.tab < 0) { s.tab = s.titleTab = f.dir->tab; s.snap = true; for (int k = 0; k < WORLDS; k++) s.railX[k] = 1e6f; }
    const int now = f.dir->tab; shell::front = now;
    // hidden from the moment a jump starts until just after it lands
    const bool jumping = fl.on && fl.t < (fl.kind == JUMP_SNAP ? .42f : .65f) + .04f, leaving = jumping || now != s.tab;
    if (shell::leaving && !s.away)                                                       // the console is taking over: everything but the name steps back. Should nothing come of it, all returns by itself
    {
        const Page& p = *shell::page(s.tab); const Row* r = shell::current(s.tab); s.away = true; s.awayFor = 0; strcpy_s(s.going, shell::depth[s.tab] || !r ? p.title : r->name);
    }
    if (s.away) { s.awayFor += dt; if (s.awayFor > 20) shell::leaving = 0; if (!shell::leaving) s.away = false; }
    s.gone = toward(s.gone, s.away && s.sweep >= 1 ? 1.0f : 0.0f, dt / .5f); const bool hidden = s.away && s.sweep >= 1;
    s.show = toward(s.show, leaving || hidden ? 0.0f : 1.0f, dt / (leaving ? .14f : .30f));
    if (leaving) { s.hold = 0; if (s.show <= 0) { s.tab = now; s.deep = shell::depth[now]; s.level[now] = (float)s.deep; s.intro = 0; s.snap = true; } }
    if (s.titleTab != now) { if ((s.titleA = toward(s.titleA, 0, dt / .10f)) <= 0) { s.titleTab = now; s.level[now] = (float)shell::depth[now]; } } else s.titleA = toward(s.titleA, hidden ? 0.0f : jumping ? .8f : 1.0f, dt / .18f);
    const int t = s.tab;

    for (int k = 0; k < WORLDS; k++)
    {
        const float x = k == now ? 180.0f : k < now ? 180.0f - 26 * (now - k) : 1196.0f - 26 * (4 - k), was = s.railX[k]; const bool jumpy = fabsf(was - x) > 300;
        if (jumpy) s.open[k] = s.label[k] = 0;                                             // crossing the screen: vanish and reappear, never sweep across the scene
        s.railX[k] = jumpy ? x : follow(was, x, dt, 13); s.open[k] = toward(s.open[k], k == now ? 1.0f : 0.0f, dt / .18f); s.label[k] = toward(s.label[k], k == now ? 0.0f : 1.0f, dt / .18f);
    }

    // in and out of pages: one number runs from page to page, and everything that moves goes by it
    { const float to = (float)shell::depth[t], gap = fabsf(to - s.level[t]); s.level[t] = toward(s.level[t], to, dt * (gap > 1 ? 9 : gap > .5f ? 6.5f : 2 + 9 * gap)); const int d = (int)(s.level[t] + .5f); if (d != s.deep) { s.deep = d; s.snap = true; s.intro = .06f; } }
    const Page& p = *shell::stack[t][s.deep]; const bool settled = s.deep == shell::depth[t]; musicStep(f, *shell::page(now), leaving, shell::asking(), s.gone > 0 || s.away);
    if (p.state == shell::LOADING) { s.wait += dt; s.intro = 0; s.snap = true; } else { s.wait = 0; if (!leaving) s.intro += dt; }

    // questions, work and short lines from the worker. A question is copied, so that it can fade out while the next one is written
    const bool asked = shell::asking(); __lwsync();
    if (asked && s.askSerial != shell::dialog.serial)
    {
        s.askSerial = shell::dialog.serial; strcpy_s(s.askText, shell::dialog.text); strcpy_s(s.askYes, shell::dialog.yes); strcpy_s(s.askNo, shell::dialog.no); s.askHoldNeeded = shell::dialog.hold; s.option = shell::dialog.careful ? 1 : 0; s.askHold = 0; heard.ask = true;
        Lines l; wrap(l, MEDIUM, 22, s.askText, kRoom, 9); s.askH = 24 + l.n * 28.0f; s.optionY = kY0 + s.askH + 8 + s.option * 50;
    }
    s.ask = toward(s.ask, asked ? 1.0f : 0.0f, dt / .22f);
    const bool working = shell::work.on && !asked; s.workFor = working ? s.workFor + dt : 0; if (working) { __lwsync(); strcpy_s(s.workText, shell::work.text); const float part = shell::work.part; s.part = part > 1 ? 1 : part; if (s.work <= 0) s.partSeen = max(0.0f, s.part); s.partSeen = follow(s.partSeen * 1000, max(0.0f, s.part) * 1000, dt, 10) * .001f; }
    s.work = toward(s.work, working && s.workFor > .25f ? 1.0f : 0.0f, dt / .25f);
    if (shell::toastLine.serial != s.toastSerial) { s.toastSerial = shell::toastLine.serial; __lwsync(); strcpy_s(s.toastText, shell::toastLine.text); s.toastFor = 2.4f + strlen(s.toastText) * .045f; s.idle = 0; }
    s.toast = toward(s.toast, s.toastFor > 0 && !hidden ? 1.0f : 0.0f, dt / .25f); s.toastFor -= dt;

    WORD hit = f.pressed; const WORD dir = direction(f); const int page = f.rt > 100 ? 1 : f.lt > 100 ? -1 : 0;
    const bool any = (hit & ~XINPUT_GAMEPAD_BACK) || dir || page; bool wake = false;
    if (any || leaving || s.away || asked || working || shell::acting) { wake = s.idle > 20 && !skin; s.idle = 0; } else s.idle += dt;
    s.quiet = toward(s.quiet, s.idle > 20 ? 1.0f : 0.0f, dt / (s.idle > 20 ? .8f : .16f)); s.drift = follow(s.drift, s.idle > 3 ? 1.0f : 0.0f, dt, 1.8f);
    if (!asked && hit & XINPUT_GAMEPAD_LEFT_SHOULDER) s.bump[0] = 1; if (!asked && hit & XINPUT_GAMEPAD_RIGHT_SHOULDER) s.bump[1] = 1;
    for (int k = 0; k < 2; k++) s.bump[k] = toward(s.bump[k], 0, dt / .25f); s.flash = toward(s.flash, 0, dt / .12f); s.nudge = follow(s.nudge, 0, dt, 16);

    // the pad: a question first, then work that can be stopped, then the list
    const bool open = !leaving && !wake && !s.away && s.show > .6f, ready = open && !asked && s.ask < .3f && !working && settled && p.state != shell::LOADING && s.intro > .1f;
    int step = 0; if (dir && dir != s.dir) { s.repeat = .40f; s.heldFor = 0; step = 1; } else if (dir) { s.heldFor += dt; if ((s.repeat -= dt) <= 0) { s.repeat = max(s.repeat + lerp(.12f, .032f, sat((s.heldFor - .6f) / 2.2f)), 0.0f); step = 2; } } s.dir = dir;
    int turn = 0; if (page && page != s.page) { s.pageRepeat = .38f; turn = 1; } else if (page && (s.pageRepeat -= dt) <= 0) { s.pageRepeat = max(s.pageRepeat + .14f, 0.0f); turn = 1; } s.page = page;
    int& sel = shell::chosen[t][s.deep]; const int down = dir == XINPUT_GAMEPAD_DPAD_DOWN ? 1 : -1; s.clicked += dt; s.still += dt;
    if (settled && shell::moved) { s.at += shell::moved; s.scroll += shell::moved; s.top[t][s.deep] = (short)(s.top[t][s.deep] + shell::moved); } if (settled) shell::moved = 0;   // the list changed around the chosen row: the row stays where it is on screen
    if (asked && open && s.ask > .5f)
    {
        const bool must = s.askHoldNeeded && !s.option; if (step == 1) { s.option ^= 1; s.askHold = 0; s.holding = false; heard.move = true; }
        int answer = 0; if (hit & XINPUT_GAMEPAD_B) answer = 2; else if (hit & XINPUT_GAMEPAD_A) { if (must) s.holding = true; else answer = s.option ? 2 : 1; }
        if (!(f.held & XINPUT_GAMEPAD_A) || !must) s.holding = false; if (s.holding) { if ((s.askHold += dt / .8f) >= 1) { s.askHold = 1; s.holding = false; answer = 1; } } else s.askHold = toward(s.askHold, 0, dt / .15f);
        if (answer) { if (answer == 1) heard.select = true; else heard.back = true; s.flash = 1; __lwsync(); shell::dialog.answer = answer; }
    }
    else if (working && open)
    {
        s.holding = false; if (hit & XINPUT_GAMEPAD_B) { shell::work.cancel = 1; heard.back = true; if (p.state == shell::LOADING) shell::back(t); }
    }
    else
    {
        if (ready && skin && skin->steal(f, step, down, hit)) step = turn = 0;
        if (ready && p.count && (step || turn))                                          // a fresh press wraps round, holding stops at the ends
        {
            const int by = turn ? page * ROWS : down * (step == 2 && s.heldFor > 4 && p.count > 100 ? 2 : 1), to = stepFrom(p, sel, by, !turn && step == 1);
            if (to != sel) { if (turn) s.top[t][s.deep] = (short)(s.top[t][s.deep] + to - sel); sel = to; s.hold = 0; s.holding = false; s.still = 0; if (s.clicked > .06f) { heard.move = true; s.clicked = 0; } }
        }
        if (ready && p.player && p.count && step && settings::now.loud != max(0, min(20, settings::now.loud - down))) { settings::now.loud -= down; mu.turn = 1; heard.move = true; }   // the player: up and down turn the volume
        const Row* c = settled ? shell::current(t) : NULL; const bool hold = c && c->flags & shell::HOLD && !(c->flags & shell::PAGE); bool go = false;
        if (ready && hit & XINPUT_GAMEPAD_A) { if (hold && shell::label(t, XINPUT_GAMEPAD_A) && !shell::acting) s.holding = true; else if (!hold) go = true; }
        if (!(f.held & XINPUT_GAMEPAD_A) || !hold || !ready) s.holding = false;
        if (s.holding) { if ((s.hold += dt / .8f) >= 1) { s.hold = 1; s.holding = false; go = true; } } else if (!shell::acting && !s.away) s.hold = toward(s.hold, 0, dt / .15f);
        const int side = f.held & XINPUT_GAMEPAD_DPAD_RIGHT || f.lx > (mu.side ? 14000 : 20000) && abs(f.lx) > abs(f.ly) ? 1 : f.held & XINPUT_GAMEPAD_DPAD_LEFT || f.lx < (mu.side ? -14000 : -20000) && abs(f.lx) > abs(f.ly) ? -1 : 0;   // the player: left and right choose a button, the triggers are the songs before and after
        if (side && side != mu.side && p.player && ready && !skin) { const int to = max(0, min(BUTTONS - 1, mu.focus + side)); if (to != mu.focus) { mu.focus = to; heard.move = true; } } mu.side = side;
        const int song = !p.player || !ready ? 0 : page && page != mu.page ? page : go && (mu.focus == BEFORE_ || mu.focus == AFTER_) ? mu.focus - PLAY_ : 0; mu.page = page; if (song) { go = false; if (shell::press(t, song > 0 ? XINPUT_GAMEPAD_DPAD_RIGHT : XINPUT_GAMEPAD_DPAD_LEFT)) { mu.bump[song > 0] = 1; s.flash = 1; heard.select = true; } }
        if (hit & XINPUT_GAMEPAD_START && open && !asked && settled) { if (p.player) { shell::back(t); heard.back = true; } else if (mu.f.loaded && shell::openPlayer(t)) heard.select = true; }   // from anywhere to the player, and back
        const WORD b = go ? !p.player ? XINPUT_GAMEPAD_A : mu.focus == SHUFFLE_ ? XINPUT_GAMEPAD_X : mu.focus == REPEAT_ ? XINPUT_GAMEPAD_Y : mu.focus == STOP_ ? XINPUT_GAMEPAD_BACK : XINPUT_GAMEPAD_A : ready && hit & XINPUT_GAMEPAD_X ? XINPUT_GAMEPAD_X : ready && hit & XINPUT_GAMEPAD_Y ? XINPUT_GAMEPAD_Y : 0;
        if (b) { if (shell::press(t, b)) { heard.select = true; s.flash = go ? 1.0f : 0; s.actFor = 0; } else s.nudge = 4; }
        if (hit & XINPUT_GAMEPAD_B && open && s.ask < .3f) { heard.back = true; if (!shell::back(t)) s.nudge = -7; }   // B with nowhere to go: the bar gives a little
    }
    // a button that takes a moment: the other rows let go and the bar fills until the console is done
    s.actFor = shell::acting || s.away ? s.actFor + dt : 0; const bool sweeping = !asked && (s.away || (!p.player && shell::acting && s.actFor > .18f && s.work <= 0 && !working)); s.sweep = toward(s.sweep, sweeping ? 1.0f : 0.0f, dt / (sweeping ? .34f : .22f));
    s.optionY = follow(s.optionY, kY0 + s.askH + 8 + s.option * 50, dt, 36);

    const int n = p.count, view = shell::chosen[t][s.deep]; short& top = s.top[t][s.deep];
    if (n) { int k = top; k = min(k, view - (view > 0 ? 1 : 0)); k = max(k, view - (ROWS - 2)); top = (short)max(0, min(k, n - ROWS)); }   // one row of the neighbourhood stays visible on both sides
    if (s.snap) { s.at = (float)view; s.scroll = (float)top; s.still = 0; } else { s.at = glide(s.at, (float)view, dt); s.scroll = glide(s.scroll, (float)top, dt); } s.snap = false;
    if (n > COUNTED && (s.placeOf != p.rows || s.placeAt != view || s.placeN != n)) { int all = 0, k = 0; for (int i = 0; i < n; i++) if (!(p.rows[i].flags & shell::HEADER)) { all++; if (i <= view) k++; } sprintf_s(s.place, "%d of %d", k, all); s.placeOf = p.rows; s.placeAt = view; s.placeN = n; }

#ifdef TEST_FAKE                                                                         // test builds: say what the pad did
    { static int a = -1, b = -1, c = -1, d = -1, e = -1; const int st = p.state; if (settled && (a != t || b != s.deep || c != view || d != st || e != shell::systemUi)) { sys::logf("hud: %u tab %d depth %d %s row %d %s%s\n", f.index, t, s.deep, st == shell::LOADING ? "loading" : st == shell::FAILED ? "failed" : "ready", view, n ? p.rows[view].name : "-", shell::systemUi ? " SYSTEM UI" : ""); a = t; b = s.deep; c = view; d = st; e = shell::systemUi; } }
    LARGE_INTEGER q0, q1, qf; QueryPerformanceCounter(&q0); static float slow, sum; static UINT most;
#endif
    out = stream.lock(); used = 0; for (int i = 0; i < PLACES; i++) place_[i].gain = dt / .16f; if (skin) skin->build(f); else build(f); stream.unlock(); drawn = used; bringPicture();
#ifdef TEST_FAKE
    QueryPerformanceCounter(&q1); QueryPerformanceFrequency(&qf); { const float ms = (q1.QuadPart - q0.QuadPart) * 1000.0f / qf.QuadPart; if (f.index > 20 && ms > slow) slow = ms; sum += ms; most = max(most, drawn); if (f.index % 300 == 299) { sys::logf("hud: %u of %u vertices, cpu %.2f ms, worst %.2f\n", most, (UINT)MAX_VERTS, sum / 300, slow); sum = slow = 0; most = 0; } }
#endif
}

static void state()
{
    dev->SetRenderState(D3DRS_ZENABLE, FALSE); dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE); dev->SetRenderState(D3DRS_HALFPIXELOFFSET, TRUE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE); dev->SetRenderState(D3DRS_HIGHPRECISIONBLENDENABLE, TRUE); dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA); dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
}
static void bind()
{
    dev->SetVertexDeclaration(decl); stream.bind(0); dev->SetVertexShader(vs); dev->SetPixelShader(ps); dev->SetTexture(0, atlas); dev->SetTexture(1, sheet); letters::bind(2, letters::signs); dev->SetTexture(3, covers);
    for (int i = 0; i < 4; i++)
    {
        if (i == 2) continue;
        dev->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        dev->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    }
}
static void rest() { dev->SetRenderState(D3DRS_HALFPIXELOFFSET, FALSE); dev->SetTexture(0, NULL); dev->SetTexture(1, NULL); dev->SetTexture(2, NULL); dev->SetTexture(3, NULL); dev->SetStreamSource(0, NULL, 0, 0); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); }
static void draw(const Frame& f)                                                         // after post::render, into the 10-bit target
{
    if (skin) { skin->draw(f); return; } if (!drawn) return; state(); bind();
#ifdef TEST_HUD_COST                                                                     // test builds: what one drawing costs, from the time forty take with nothing else on the GPU
    if (tick % 150 == 149)
    {
        LARGE_INTEGER a, b, c, d, q; dev->BlockUntilIdle(); QueryPerformanceCounter(&a); dev->DrawPrimitive(D3DPT_QUADLIST, 0, drawn / 4); dev->BlockUntilIdle(); QueryPerformanceCounter(&b);
        QueryPerformanceCounter(&c); for (int i = 0; i < 41; i++) dev->DrawPrimitive(D3DPT_QUADLIST, 0, drawn / 4); dev->BlockUntilIdle(); QueryPerformanceCounter(&d); QueryPerformanceFrequency(&q);
        sys::logf("hud: gpu %.3f ms a frame, %u vertices, tab %d\n", ((d.QuadPart - c.QuadPart) - (b.QuadPart - a.QuadPart)) * 1000.0f / q.QuadPart / 40, drawn, s.tab);
    }
#endif
    dev->DrawPrimitive(D3DPT_QUADLIST, 0, drawn / 4);
    rest();
}
}
