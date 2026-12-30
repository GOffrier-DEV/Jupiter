// Full screen: the picture viewer and the film player. While fullscreen() is true the scene is not drawn; draw() makes the whole picture instead.
// Worker thread: openPictures, openFilm, checkpoint. Render thread: update, draw, present. Films use the SDK's XAV player, which needs the x
#pragma once
#include "mediaui_vs.h"
#include "mediaui_ps.h"
#include "mediaui_pic_ps.h"
namespace media_view
{
enum Mode { CLOSED, PICTURES, FILM };
#ifdef TEST_MEDIA
static volatile LONG snapNow, press;                                                     // tests: save a picture; a button the script presses
#endif
static volatile LONG mode, request, closed;                                              // request: a Mode the worker asks for; closed goes up when the user comes back
static bool leaving() { return mode == CLOSED && request == FILM && !film_memory::dark(); }        // a film was opened: the scene fades out first, and buttons do nothing
static bool fullscreen() { const LONG r = request; return mode != CLOSED || r == PICTURES || r == FILM && film_memory::dark(); }

// ---- text and shapes, with the letters of letters.h
enum { MAX_VERTS = 10000 }; using letters::MEDIUM; using letters::SEMI; using letters::RING; using letters::SOLID; using letters::Glyph; using letters::glyph; using letters::atlas; using letters::atlasW; using letters::atlasH; using letters::atlasSpread; using letters::width; using letters::shortened;
struct Vert { float x, y, u, v; DWORD col; float gain, bias; };
static D3DVertexShader* vs; static D3DPixelShader *psUi, *psPic; static D3DVertexDeclaration* decl; static Stream<Vert> stream; static Vert* out; static int used, pics;   // the first "pics" quads are pictures
static const DWORD kText = 0xE8ECE6, kDim = 0xA8B0AA, kAccent = 0x9FD36A;

static void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, DWORD c0, DWORD c1, float gain, float bias)   // c0 top, c1 bottom
{
    if (used + 4 > MAX_VERTS) return; if (bias == .5f) gain *= (float)outH / H; const float x[4] = { x0, x1, x1, x0 }, y[4] = { y0, y0, y1, y1 }, u[4] = { u0, u1, u1, u0 }, v[4] = { v0, v0, v1, v1 }; for (int i = 0; i < 4; i++) { out->x = x[i]; out->y = y[i]; out->u = u[i]; out->v = v[i]; out->col = i < 2 ? c0 : c1; out->gain = gain; out->bias = bias; out++; } used += 4;
}
static DWORD shade(DWORD rgb, float a) { return rgb | (DWORD)(sat(a) * 255 + .5f) << 24; }
static void box(float x0, float y0, float x1, float y1, DWORD c0, DWORD c1) { const float u = (glyph[SOLID].x + 4) / atlasW, v = (glyph[SOLID].y + 4) / atlasH; quad(x0, y0, x1, y1, u, v, u, v, c0, c1, 0, 1); }
static void text(int face, float size, float x, float y, const char* t, DWORD rgb, float a)   // baseline start, with a soft dark edge
{
    if (a < .01f) return; int n; letters::lay(face, t, n);
    for (int pass = 0; pass < 2; pass++) { const DWORD col = pass ? shade(rgb, a) : shade(0, a * .6f); for (int i = 0; i < n; i++) { const letters::Spot& g = letters::spot[i]; const float l = x + g.x * size, d = y + g.y * size; quad(l, d, l + g.w * size, d + g.h * size, g.u0, g.v0, g.u1, g.v1, col, col, pass ? g.gain * size : 2.6f, pass ? .5f : 1.3f); } }
}
static void clipped(int face, float size, float x, float y, float room, const char* t, DWORD rgb, float a) { char s[300]; text(face, size, x, y, shortened(face, size, t, room, s, sizeof s), rgb, a); }
static float hint(float x, float y, const char* b, const char* t, float a)               // a button and what it does; returns where the next one starts
{
    if (strlen(b) == 1) { const Glyph& g = glyph[RING]; const float w = g.w * .5f; const DWORD c = shade(kAccent, a); quad(x, y - 7 - w * .5f, x + w, y - 7 + w * .5f, g.x / atlasW, g.y / atlasH, (g.x + g.w) / atlasW, (g.y + g.h) / atlasH, c, c, atlasSpread, .5f); text(SEMI, 17, x + (w - width(SEMI, 17, b)) * .5f, y - 1, b, kAccent, a); x += w + 6; }
    else { text(SEMI, 17, x, y - 1, b, kAccent, a); x += width(SEMI, 17, b) + 8; } text(MEDIUM, 18, x, y, t, kText, a); return x + width(MEDIUM, 18, t) + 26;
}

// ---- pictures
struct Pad { WORD hit, held; float lt, rt, rx, ry, lx, ly; }; static Pad pad;
struct Slot { D3DTexture tex; BYTE* mem; volatile LONG state; int index, w, h, fullW, fullH; media_image::Fault fault; UINT seen; }; static Slot slotOf[3];   // state 0 free, 1 being read, 2 ready, 3 failed
static char (*path)[260]; static int count, cur, ahead = 1; static CRITICAL_SECTION door; static HANDLE bell; static volatile LONG stopRead, busyRead; static volatile bool active; static volatile int need[3];
static int shown = -1, before = -1; static float fade, age, ageBefore, zoom = 1, panX, panY, showInfo, shownFor; static int turn; static bool slides;
enum { PIC_W = 1920, PIC_H = 1088, PITCH = PIC_W * 4 };

struct Hold { CRITICAL_SECTION& c; Hold(CRITICAL_SECTION& x) : c(x) { EnterCriticalSection(&c); } ~Hold() { LeaveCriticalSection(&c); } };
static void readPicture(Slot& s, int i)
{
    char p[260]; EnterCriticalSection(&door); strcpy_s(p, path[i]); LeaveCriticalSection(&door); media_image::Picture k; const DWORD t = GetTickCount(); const bool ok = media_image::load(p, PIC_W, PIC_H - 8, k, &stopRead); s.fault = k.fault; s.fullW = k.fullW; s.fullH = k.fullH;
    sys::logf("media: picture %d of %d, %ux%u to %dx%d in %u ms%s%s\n", i + 1, count, k.fullW, k.fullH, k.w, k.h, GetTickCount() - t, ok ? "" : ", ", ok ? "" : k.fault == media_image::CANCELLED ? "given up" : media_image::kFault[k.fault]);
    if (ok) { for (int y = 0; y < k.h; y++) { DWORD* o = (DWORD*)(s.mem + y * PITCH); memcpy(o, k.px + y * k.w, k.w * 4); if (k.w < PIC_W) o[k.w] = o[k.w - 1]; } if (k.h < PIC_H) { DWORD* o = (DWORD*)(s.mem + k.h * PITCH); memcpy(o, k.px + (k.h - 1) * k.w, k.w * 4); if (k.w < PIC_W) o[k.w] = k.px[k.h * k.w - 1]; } media_image::release(k); s.w = k.w; s.h = k.h; }   // one texel of border, or the filter would pick up the last picture
    InterlockedExchange(&s.state, ok ? 2 : k.fault == media_image::CANCELLED ? 0 : 3); if (s.state == 0) s.index = -1;
}
static UINT frameNow;
static DWORD WINAPI reader(void*)
{
    for (;;)
    {
        WaitForSingleObject(bell, 50); if (!active) continue; busyRead = 1; stopRead = 0;
        for (int n = 0; n < 3 && active; n++)
        {
            const int i = need[n]; if (i < 0) continue; bool have = false; for (int k = 0; k < 3; k++) if (slotOf[k].state && slotOf[k].index == i) have = true; if (have) continue;
            int best = -1; for (int k = 0; k < 3; k++) { const Slot& s = slotOf[k]; if (s.state && (s.index == need[0] || s.index == need[1] || s.index == need[2])) continue; if (k == shown || k == before || frameNow - s.seen < 4) continue; best = k; } if (best < 0) continue;
            Slot& s = slotOf[best]; s.index = i; s.state = 1; readPicture(s, i); break;
        }
        busyRead = 0; bool more = false; if (active) for (int n = 0; n < 3; n++) if (need[n] >= 0) { bool have = false; for (int k = 0; k < 3; k++) if (slotOf[k].state && slotOf[k].index == need[n]) have = true; if (!have) more = true; } if (more) SetEvent(bell);
    }
}
static void ask() { need[0] = cur; need[1] = count > 1 ? (cur + ahead + count) % count : -1; need[2] = count > 2 ? (cur - ahead + count) % count : -1; for (int k = 0; k < 3; k++) if (slotOf[k].state == 1 && slotOf[k].index != need[0] && slotOf[k].index != need[1] && slotOf[k].index != need[2]) stopRead = 1; SetEvent(bell); }
static bool openPictures(char (*list)[260], int n, int start, bool show)                 // takes over the list (from media_image::big)
{
    if (n < 1 || request || fullscreen()) { media_image::toss(list); return false; }
    Hold hold(door); for (int k = 0; k < 3; k++) { Slot& s = slotOf[k]; s.state = 0; s.index = -1; s.seen = 0; if (!s.mem) s.mem = (BYTE*)XPhysicalAlloc(PITCH * PIC_H, MAXULONG_PTR, 4096, PAGE_READWRITE | PAGE_WRITECOMBINE); if (!s.mem) { media_image::toss(list); for (int j = 0; j < k; j++) { XPhysicalFree(slotOf[j].mem); slotOf[j].mem = NULL; } return false; } XGSetTextureHeaderEx(PIC_W, PIC_H, 1, 0, D3DFMT_LIN_X8R8G8B8, 0, 0, 0, 0, PITCH, &s.tex, NULL, NULL); XGOffsetResourceAddress(&s.tex, s.mem); }
    media_image::toss(path); path = list; count = n; cur = max(0, min(n - 1, start)); ahead = 1; shown = before = -1; fade = 1; zoom = 1; panX = panY = 0; turn = 0; slides = show; showInfo = 4; shownFor = 0; ask(); active = true; InterlockedExchange(&request, PICTURES); return true;
}
static void go(int d) { if (count < 2) return; ahead = d; cur = (cur + d + count) % count; shownFor = 0; ask(); }
static void place(const Slot& s, float a, float life, bool now)                          // one picture quad: fitted, turned, zoomed, faded
{
    const int r = now ? turn : 0; const float w = (float)(r & 1 ? s.h : s.w), h = (float)(r & 1 ? s.w : s.h), k = min(2.0f, min(W / w, H / h)); float z = now ? zoom : 1; float dx = now ? panX : 0, dy = now ? panY : 0;
    if (slides) { const float t = min(1.0f, life / 7.0f), d = s.index & 1 ? 1 - t : t; z *= 1.02f + .07f * d; dx += (s.index % 3 - 1) * 14 * (d - .5f); }
    const float hw = w * k * z * .5f, hh = h * k * z * .5f, cx = W * .5f + dx, cy = H * .5f + dy, u = (float)s.w / PIC_W, v = (float)s.h / PIC_H; const float X[4] = { cx - hw, cx + hw, cx + hw, cx - hw }, Y[4] = { cy - hh, cy - hh, cy + hh, cy + hh }, U[4] = { 0, u, u, 0 }, V[4] = { 0, 0, v, v };
    for (int i = 0; i < 4; i++) { const int j = (i + 4 - r) & 3; out->x = X[i]; out->y = Y[i]; out->u = U[j]; out->v = V[j]; out->col = shade(0xffffff, a); out->gain = 0; out->bias = 1; out++; } used += 4; pics++;
}
static int picSlot[2];
static void pictures(float dt)
{
    const WORD hit = pad.hit; if (hit) showInfo = 3.5f; bool moved = false;
    if (hit & XINPUT_GAMEPAD_B) { mode = CLOSED; active = false; stopRead = 1; return; }
    if (hit & (XINPUT_GAMEPAD_DPAD_RIGHT | XINPUT_GAMEPAD_RIGHT_SHOULDER)) { go(1); moved = true; } if (hit & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_LEFT_SHOULDER)) { go(-1); moved = true; }
    if (hit & XINPUT_GAMEPAD_A) { slides = !slides; if (slides) { zoom = 1; panX = panY = 0; turn = 0; shownFor = 0; showInfo = 1.5f; } } if (hit & XINPUT_GAMEPAD_Y && !slides) { turn = (turn + 1) & 3; zoom = 1; panX = panY = 0; } if (hit & XINPUT_GAMEPAD_X) { zoom = 1; panX = panY = 0; }
    if (slides && shown >= 0 && slotOf[shown].index == cur && (shownFor += dt) > 6) go(1); if (slides && shown < 0 && (shownFor += dt) > 6) go(1);
    int k = -1; for (int i = 0; i < 3; i++) if (slotOf[i].state == 2 && slotOf[i].index == cur) k = i; const bool failed = k < 0 && (slotOf[0].state == 3 && slotOf[0].index == cur || slotOf[1].state == 3 && slotOf[1].index == cur || slotOf[2].state == 3 && slotOf[2].index == cur);
    if ((k >= 0 && k != shown) || (failed && shown >= 0)) { before = shown; ageBefore = age; shown = k; age = 0; fade = 0; zoom = 1; panX = panY = 0; turn = 0; }
    fade = min(1.0f, fade + dt / (slides ? .9f : .25f)); age += dt; ageBefore += dt; if (fade >= 1) before = -1;
    if (!slides && shown >= 0) { const float g = pad.rt - pad.lt, was = zoom; if (g) { zoom = max(1.0f, min(8.0f, zoom * expf(g * dt * 1.1f))); panX *= zoom / was; panY *= zoom / was; } const Slot& s = slotOf[shown]; const float w = (float)(turn & 1 ? s.h : s.w), h = (float)(turn & 1 ? s.w : s.h), q = min(2.0f, min(W / w, H / h)) * zoom; panX -= pad.lx * dt * 620; panY += pad.ly * dt * 620; const float mx = max(0.0f, (w * q - W) * .5f), my = max(0.0f, (h * q - H) * .5f); panX = max(-mx, min(mx, panX)); panY = max(-my, min(my, panY)); }
    if (before >= 0) { slotOf[before].seen = frameNow; picSlot[pics] = before; place(slotOf[before], shown >= 0 ? 1.0f : 1 - fade, ageBefore, false); } if (shown >= 0) { slotOf[shown].seen = frameNow; picSlot[pics] = shown; place(slotOf[shown], fade, age, true); }
   
    showInfo -= dt; const float a = failed ? 1 : sat(showInfo * 2); char t[96]; const char* name = !_strnicmp(path[cur], "http:", 5) ? "" : media_files::leaf(path[cur]);
    if (failed) { const char* m = "This picture cannot be shown"; for (int i = 0; i < 3; i++) if (slotOf[i].state == 3 && slotOf[i].index == cur) m = media_image::kFault[slotOf[i].fault]; text(MEDIUM, 28, (W - width(MEDIUM, 28, m)) * .5f, 350, m, kText, 1); }
    else if (shown < 0 && age > .4f) text(MEDIUM, 24, (W - width(MEDIUM, 24, "Opening")) * .5f, 350, "Opening", kDim, 1);
    if (a > .01f) { box(0, 560, W, H, 0, shade(0, .78f * a)); clipped(SEMI, 26, 96, 640, 820, name, kText, a); sprintf_s(t, "%d of %d", cur + 1, count); text(MEDIUM, 20, 1184 - width(MEDIUM, 20, t), 640, t, kDim, a); float x = hint(96, 672, "A", slides ? "Stop slideshow" : "Slideshow", a); if (!slides) { x = hint(x, 672, "Y", "Turn", a); x = hint(x, 672, "LT RT", "Zoom", a); } hint(x, 672, "B", "Back", a); }
}

// ---- films
static volatile int wide, high;                                                          // the film's picture, 0 = not known
static const media_player::Player* player; static char filmPath[512], filmName[256], filmError[96]; static DWORD startAt; static float info, errorFor, seekIn; static double pos, len, target; static int rate, fill_; static bool paused, canSeek, seeking, went; static volatile DWORD placeNow, placeOf; static media_player::Picture picture; static bool own; static float ownAt[4];   // own: the player draws the picture itself, there, in pixels of the screen
static bool nerds; static ULONGLONG fileSize; static float drawMs, drawWorst, waitMs, waitWorst; static int timed, lateNow, lateBefore; static media_player::Sheet sheet; static float peak[6]; static int shownFrames, newPictures, lateFrames; static float perSecond, pictureRate; static DWORD since; static ULONGLONG lastPicture;
static struct Cost { float wait, own, waitMost, ownMost, lastWait, lastOwn; } cost;            // the drawing thread's time in a film: in the player, and in our own part; film_trial.h takes it
struct Tracks { bool open; int count[2]; JupiterFilmTrack* t[2]; int cap[2]; int col, row[2], top[2]; float hold; DWORD asked, changed; }; static Tracks tracks;   // count -1: the player cannot say
static bool holdTracks(int k, int n)                                                       // room for n tracks of a kind; what is there stays
{
    if (n <= tracks.cap[k]) return true; const int c = max(n + n / 2, 256); JupiterFilmTrack* const m = (JupiterFilmTrack*)media_image::big(c * sizeof(JupiterFilmTrack)); if (!m) return false;
    if (tracks.t[k]) memcpy(m, tracks.t[k], tracks.cap[k] * sizeof *m); media_image::toss(tracks.t[k]); tracks.t[k] = m; tracks.cap[k] = c; return true;
}
static int chosenTrack(int k) { for (int i = 0; i < tracks.count[k]; i++) if (tracks.t[k][i].chosen) return i; return -1; }
static void learnTracks(bool now = false)                                                // twice a second while somebody looks
{
    const DWORD t = GetTickCount(); if (!now && t - tracks.asked < 500) return; tracks.asked = t; for (int k = 0; k < 2; k++) { JupiterFilmTrack t; int n = player ? player->about(k, 0, t) : -1; if (n > 0 && !holdTracks(k, n)) n = tracks.cap[k]; for (int i = 0; i < n; i++) if (player->about(k, i, tracks.t[k][i]) < 0) { n = -1; break; } tracks.count[k] = n; }
}
static void openFilm(const char* p, const char* name, DWORD from) { strncpy_s(filmPath, p, _TRUNCATE); letters::copy(filmName, sizeof filmName, name); startAt = from; InterlockedExchange(&request, FILM); }
static void device();
static void shut() { if (player) player->close(); player = NULL; device(); film_memory::restore(); }
static void refuse() { shut(); const bool gone = _strnicmp(filmPath, "http://", 7) && GetFileAttributesA(filmPath) == 0xffffffff; strcpy_s(filmError, gone ? "This film is no longer there" : "This film's format isn't supported yet"); errorFor = 5; sys::logf("media: %s\n", filmError); }
// ---- a film without a picture. A player may neither fail nor show anything: after 15 s in which nothing went on, the film is refused like any other. A paused film and one that is only sound may stay dark
static struct Dark { int who; bool seen, ever, sound; float still, all, ask, part; double high[2]; } dark;   // who: which player and try. seen: it has shown a picture; ever: this or an earlier one has. still: seconds without progress
static void begin()
{
    filmError[0] = 0; errorFor = 0; info = 4; wide = high = 0; pos = len = target = 0; rate = 0; paused = seeking = went = canSeek = false; seekIn = 0; placeNow = placeOf = 0; ZeroMemory(&dark, sizeof dark); for (int k = 0; k < 2; k++) media_image::toss(tracks.t[k]); ZeroMemory(&tracks, sizeof tracks); tracks.count[0] = tracks.count[1] = -1; const DWORD t = GetTickCount(); film_memory::release(); const media_player::Player* p = media_player::pick(filmPath); p->volume(media_files::volume * .01f); if (p->open(filmPath, startAt)) { player = p; since = 0; lateFrames = lateBefore = 0; WIN32_FILE_ATTRIBUTE_DATA d; fileSize = _strnicmp(filmPath, "http", 4) && GetFileAttributesExA(filmPath, GetFileExInfoStandard, &d) ? (ULONGLONG)d.nFileSizeHigh << 32 | d.nFileSizeLow : 0; if (p->watch) p->watch(nerds); } else refuse(); sys::logf("media: film opened in %u ms\n", GetTickCount() - t);
}
static bool higher(int k, double v, double step) { if (v < dark.high[k] * (k ? 1.1 : 1) + step) return false; dark.high[k] = v; return true; }
static bool goesOn()                                                                     // read or decoded further than ever before: a slow drive needs its time. Only records count, for bytes a tenth more than the last, or a film that is read to its end in vain would never be refused
{
    using namespace media_player; const char* name; if (first::on) { JupiterFilmFigures f; if (!plugins::engineFigures(f, name)) return false; const bool a = higher(0, f.decoded - f.dropped, 1), b = higher(1, f.waiting, 65536); return a || b; } if (!xav::player || !xav::status) return false;
    bool a = higher(0, xav::player->GetPlayerState(), 1); if (xav::status->IsBuffering()) { const float part = xav::status->GetFractionBufferingCompleted(); a = a || part != dark.part; dark.part = part; } JupiterFilmStats s; return plugins::filmStats(s, name) && s.reads && higher(1, s.fileWaiting, 65536) || a;
}
static bool tooDark(const media_player::Info& i, bool shows, float dt)                   // every frame of a film
{
    using namespace media_player; const int who = first::on ? 1 : media_supply::always ? 3 : 2; if (who != dark.who) { const bool ever = dark.ever; ZeroMemory(&dark, sizeof dark); dark.who = who; dark.ever = ever; }   // another player took over: it gets its own time
    if (shows) { if (!dark.seen) sys::logf("media: first picture after %.1f s\n", dark.all); dark.seen = dark.ever = true; } if (!first::on && i.state == PLAYING && xav::status && xav::status->IsAudioOnly()) dark.sound = true;
    dark.all += dt; if (dark.seen || dark.sound || paused || i.state == PAUSED) return false; if (seekIn > 0) dark.still = 0; dark.still += min(dt, .25f); if ((dark.ask -= dt) <= 0) { dark.ask = .5f; if (goesOn()) dark.still = 0; } if (dark.still < 15) return false;
    sys::logf("media: no picture after %.1f s, %.1f of them without progress\n", dark.all, dark.still); return true;
}
static void normal() { if (rate) { rate = 0; player->speed(1); } }
// ---- "Stats for nerds": Y shows and hides it, and it stays on for the next film
static void tick(float dt) { static float hz; if (!hz) { XVIDEO_MODE m; XGetVideoMode(&m); hz = m.RefreshRate > 40 ? m.RefreshRate : 60; } shownFrames++; const int late = (int)(dt * hz + .5f) - 1; if (late > 0 && went && !paused) lateFrames += late; const ULONGLONG p = player->newest(); if (p != lastPicture) { lastPicture = p; newPictures++; } }
// How much a film is enlarged, in pixels of the screen. One that is almost as large as the screen is shown pixel for pixel with a narrow border instead: enlarging it by a few pixels only blurs it. Its corner always falls on a whole pixel
static bool square() { return fabsf(outW * 9.0f / (outH * 16.0f) - 1) < .02f; }           // false: a wide mode with 4:3 pixels, 640x480 for example
static void sizeOf(const media_player::Picture& p, float& w, float& h) { const float a = W / p.w, b = H / p.h, k = fill_ ? max(a, b) : min(a, b), s = (float)outW / W; if (square() && !fill_ && k * s > 1 && k * s < 1.05f) { w = p.w; h = p.h; return; } w = floorf(p.w * k * outW / W + .5f); h = floorf(p.h * k * outH / H + .5f); }
static void gather()                                                                     // twice a second, so that it can be read
{
    const DWORD now = GetTickCount(), ms = now - since; if (ms < 500) return; if (since && ms < 2000) { perSecond = shownFrames * 1000.0f / ms; pictureRate = newPictures * 1000.0f / ms; } since = now; lateNow = lateFrames - lateBefore; lateBefore = lateFrames; shownFrames = newPictures = 0; ZeroMemory(&sheet, sizeof sheet); if (player->stats) player->stats(sheet);
    XVIDEO_MODE m; XGetVideoMode(&m); if (picture.w > 0 && (pics || own)) { float w, h; sizeOf(picture, w, h); sheet.add(0, "Shown as", "%.0f x %.0f, %.0f%%%s", w, h, h * 100 / picture.h, fill_ ? ", edges cut" : ""); }
    sheet.add(0, "On screen", "%.1f new pictures/s", pictureRate); sheet.add(0, "Screen", "%u x %u%s, %.1f of %.1f Hz", m.dwDisplayWidth, m.dwDisplayHeight, m.fIsInterlaced ? "i" : "p", perSecond, m.RefreshRate); if (outW != (int)m.dwDisplayWidth || outH != (int)m.dwDisplayHeight) sheet.add(0, "Drawn at", "%d x %d", outW, outH); sheet.add(0, "Missed", "%d refreshes, %d just now", lateFrames, lateNow);
    if (timed) { sheet.add(0, "Drawing", "%.1f ms, at most %.1f", drawMs / timed, drawWorst); sheet.add(0, "Waiting", "%.1f ms, at most %.1f, for the decoder", waitMs / timed, waitWorst); } drawMs = drawWorst = waitMs = waitWorst = 0; timed = 0;
    sheet.add(1, "Volume", "%d%%", media_files::volume); const char* dot = strrchr(filmPath, '.'); if (_strnicmp(filmPath, "http", 4)) { if (fileSize) { const double size = (double)fileSize; if (len > 0) sheet.add(1, "File", "%.5s, %.1f MB, %.0f kbit/s", dot ? dot + 1 : "?", size / 1048576, size / 125 / len); else sheet.add(1, "File", "%.5s, %.1f MB", dot ? dot + 1 : "?", size / 1048576); } } else sheet.add(1, "File", "from the network");
    learnTracks(true); const int a = chosenTrack(0), b = chosenTrack(1); if (tracks.count[0] > 0) { if (a >= 0) sheet.add(1, "Sound track", "%d of %d", a + 1, tracks.count[0]); else sheet.add(1, "Sound track", "none of %d", tracks.count[0]); } if (tracks.count[1] > 0) { if (b >= 0) sheet.add(1, "Subtitles", "%d of %d, %s, on", b + 1, tracks.count[1], tracks.t[1][b].format[0] ? tracks.t[1][b].format : "?"); else sheet.add(1, "Subtitles", "off, %d in the film", tracks.count[1]); } else if (!tracks.count[1]) sheet.add(1, "Subtitles", "none in the film");
    MEMORYSTATUS y; GlobalMemoryStatus(&y); sheet.add(1, "Memory free", "%u MB", (UINT)(y.dwAvailPhys >> 20));
}
static void plain(int face, float size, float x, float y, float room, const char* t, DWORD rgb)   // no soft edge: it stands on a dark box, and there is a lot of it
{
    const DWORD col = shade(rgb, 1); int n; letters::lay(face, t, n); for (int i = 0; i < n; i++) { const letters::Spot& g = letters::spot[i]; const float l = x + g.x * size, d = y + g.y * size; if ((g.x + g.w) * size > room) return; quad(l, d, l + g.w * size, d + g.h * size, g.u0, g.v0, g.u1, g.v1, col, col, g.gain * size, .5f); }
}
static void overlay(float dt)
{
    gather(); const float x0 = 64, y0 = 40, half = 576, row = 23; const int rows = max(sheet.n[0], sheet.n[1] + 2); box(x0, y0, W - x0, y0 + 48 + rows * row, shade(0x05080A, .80f), shade(0x05080A, .80f)); plain(SEMI, 17, x0 + 16, y0 + 26, 540, "VIDEO", kAccent); plain(SEMI, 17, x0 + half + 16, y0 + 26, 540, "AUDIO", kAccent);
    for (int s = 0; s < 2; s++) for (int i = 0; i < sheet.n[s]; i++) { const float x = x0 + 16 + s * half, y = y0 + 52 + i * row; plain(MEDIUM, 16, x, y, 116, sheet.line[s][i].name, kDim); plain(MEDIUM, 16, x + 124, y, half - 156, sheet.line[s][i].value, kText); }
    float p[6] = { 0 }; if (!player->levels || !player->levels(p)) return; static const char* const k[6] = { "L", "R", "C", "LFE", "BL", "BR" }; const float x = x0 + 16 + half, y = y0 + 52 + sheet.n[1] * row; plain(MEDIUM, 16, x, y + row * .5f, 116, "Levels", kDim);
    for (int i = 0; i < 6; i++) { peak[i] = max(p[i], peak[i] - dt * .8f); const float db = peak[i] > .001f ? 20 * log10f(peak[i]) : -60, f = sat((db + 60) / 60), a = x + 124 + i * 70, b = y + 2; box(a, b - 10, a + 58, b - 4, shade(0xffffff, .18f), shade(0xffffff, .18f)); if (f > 0) box(a, b - 10, a + 58 * f, b - 4, shade(peak[i] > .99f ? 0xE07A50 : kAccent, 1), shade(peak[i] > .99f ? 0xE07A50 : kAccent, 1)); plain(MEDIUM, 14, a, b + 13, 58, k[i], kDim); }
}
// ---- BACK in a film: its sound tracks and subtitles, to choose while it plays on. What cannot be played is listed too. A choice made here is remembered, see media_tracks.h
static void trackText(int k, int i, char* a, int capA, char* b, int capB)                // two lines: which one, and what it is
{
    const JupiterFilmTrack& t = tracks.t[k][i]; char c[40] = ""; _snprintf_s(a, capA, _TRUNCATE, "%d  %s%s%s", i + 1, media_tracks::languageOf(t.language), t.title[0] ? " - " : "", t.title); letters::whole(a, capA); if (!k && t.channels > 0) sprintf_s(c, t.rate > 0 ? ", %d ch, %d Hz" : ", %d ch", t.channels, t.rate); if (k) strcpy_s(c, t.picture ? ", picture" : ", text");
    _snprintf_s(b, capB, _TRUNCATE, "%s%s%s%s%s", t.format[0] ? t.format : "Unknown format", c, t.standard ? ", default" : "", t.forced ? ", forced" : "", t.playable ? "" : ", not supported");
}
static bool chooseTrack(int k, int i, bool byHand = false)                              // i -1: no subtitles. byHand: keep it for this film and the next ones
{
    if (i >= tracks.count[k] || i < 0 && !k || i >= 0 && !tracks.t[k][i].playable) return false; if (i == chosenTrack(k)) { if (byHand) media_tracks::remember(media_files::hash(filmPath), k, i, i < 0 ? NULL : &tracks.t[k][i]); return true; } char a[320] = "none", b[120] = ""; if (i >= 0) trackText(k, i, a, sizeof a, b, sizeof b); const bool ok = player->track(k, i); sys::logf("media: %s chosen at %.1f s: %s%s%s%s\n", k ? "subtitles" : "sound track", pos, a, b[0] ? ", " : "", b, ok ? "" : ": REFUSED"); if (ok && byHand) media_tracks::remember(media_files::hash(filmPath), k, i, i < 0 ? NULL : &tracks.t[k][i]); tracks.changed = GetTickCount() | 1; learnTracks(true); return ok;
}
static void openTracks() { tracks.open = true; tracks.col = 0; tracks.hold = 0; learnTracks(true); for (int k = 0; k < 2; k++) { tracks.top[k] = 0; tracks.row[k] = max(0, chosenTrack(k) + k); } }   // the subtitles' first row is "Off"
static void tracksPad(WORD hit, float dt)
{
    if (hit & (XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_BACK)) { tracks.open = false; info = 0; return; } learnTracks(); if (tracks.count[0] < 0) return; if (hit & XINPUT_GAMEPAD_DPAD_LEFT) tracks.col = 0; if (hit & XINPUT_GAMEPAD_DPAD_RIGHT) tracks.col = 1;
    const int k = tracks.col, rows = tracks.count[k] + k; int d = (hit & XINPUT_GAMEPAD_DPAD_DOWN ? 1 : 0) - (hit & XINPUT_GAMEPAD_DPAD_UP ? 1 : 0); if (d) tracks.hold = .4f; else if (pad.held & (XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN)) { if ((tracks.hold -= dt) <= 0) { tracks.hold = .09f; d = pad.held & XINPUT_GAMEPAD_DPAD_DOWN ? 1 : -1; } }
    int& r = tracks.row[k]; r = max(0, min(rows - 1, r + d)); if (hit & XINPUT_GAMEPAD_A && rows) chooseTrack(k, r - k, true);
}
static void cut(int face, float size, float x, float y, float room, const char* t, DWORD rgb) { char s[300]; plain(face, size, x, y, room + size, shortened(face, size, t, room, s, sizeof s), rgb); }
static void drawTracks()
{
    enum { SEEN = 8 }; const float x0 = 64, y0 = 36, half = 576, high = 45, first = 108; box(x0, y0, W - x0, 522, shade(0x05080A, .93f), shade(0x05080A, .93f)); plain(SEMI, 22, x0 + 24, y0 + 32, 600, "Sound and subtitles", kText);
    if (tracks.count[0] < 0) { plain(MEDIUM, 20, x0 + 24, 250, 1100, "Not available for this film: the console's own player plays it, and it cannot switch tracks.", kDim); hint(x0 + 24, 508, "B", "Close", 1); return; }
    for (int k = 0; k < 2; k++)
    {
        const bool here = tracks.col == k; const int n = tracks.count[k], rows = n + k, on = chosenTrack(k); const float x = x0 + 12 + k * half; int& top = tracks.top[k]; const int r = tracks.row[k] = max(0, min(rows - 1, tracks.row[k])); if (r < top) top = r; if (r >= top + SEEN) top = r - SEEN + 1; top = max(0, min(top, rows - SEEN));
        char h[64]; if (!n) sprintf_s(h, k ? "SUBTITLES  none in this film" : "SOUND  none in this film"); else if (on < 0) sprintf_s(h, k ? "SUBTITLES  off, %d there" : "SOUND  none of %d", n); else sprintf_s(h, k ? "SUBTITLES  %d of %d" : "SOUND  %d of %d", on + 1, n); plain(SEMI, 16, x + 12, y0 + 60, 520, h, here ? kAccent : kDim);
        for (int i = top; i < min(rows, top + SEEN); i++)
        {
            const float y = first + (i - top) * high; const int j = i - k; const bool off = j < 0, is = j == on, can = off || tracks.t[k][j].playable != 0; char a[320] = "Off", b[120] = ""; if (!off) trackText(k, j, a, sizeof a, b, sizeof b);
            if (i == r && here) box(x, y, x + half - 24, y + high - 3, shade(0xffffff, .16f), shade(0xffffff, .16f)); if (is) box(x, y, x + 5, y + high - 3, shade(kAccent, 1), shade(kAccent, 1)); const DWORD c = !can ? 0x687068 : is ? kAccent : kText; cut(MEDIUM, 19, x + 14, y + (off ? 27 : 19), 500, a, c); if (b[0]) cut(MEDIUM, 15, x + 14, y + 36, 500, b, can ? kDim : 0x687068);
        }
        if (rows > SEEN) { const float t = first, all = SEEN * high - 3, u = t + all * top / rows, v = all * SEEN / rows, q = x + half - 18; box(q, t, q + 3, t + all, shade(0xffffff, .12f), shade(0xffffff, .12f)); box(q, u, q + 3, u + v, shade(0xffffff, .5f), shade(0xffffff, .5f)); }
    }
    float q = hint(x0 + 24, 508, "A", "Choose", 1); q = hint(q, 508, "Left Right", "Sound or subtitles", 1); hint(q, 508, "B", "Close", 1);
}
static const char* spoken(const char* t)                                                 // a line of subtitles without the codes of the ASS format: {\...} says how it looks, \N breaks the line. NULL stays NULL
{
    static char s[1024]; if (!t) return NULL; int n = 0; while (*t && n + 1 < (int)sizeof s) { if (*t == '{' && t[1] == '\\') if (const char* e = strchr(t, '}')) { t = e + 1; continue; } if (*t == '\\' && (t[1] == 'N' || t[1] == 'n' || t[1] == 'h')) { s[n++] = t[1] == 'h' ? ' ' : '\n'; t += 2; continue; } s[n++] = *t++; }
    s[n] = 0; letters::whole(s, sizeof s); return s;
}
static void film(float dt)
{
    if (errorFor > 0) { text(MEDIUM, 28, (W - width(MEDIUM, 28, filmError)) * .5f, 350, filmError, kText, 1); clipped(MEDIUM, 20, 96, 640, 1000, filmName, kDim, 1); hint(96, 672, "B", "Back", 1); if ((errorFor -= dt) <= 0 || pad.hit & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B)) { errorFor = 0; mode = CLOSED; } return; }
    media_player::Info i; player->look(i); if (i.state == media_player::FAILED) { refuse(); return; } if (i.length > 0) len = i.length; canSeek = i.canSeek && len > 0; if (!seeking) pos = i.at; if (i.state == media_player::PLAYING) { went = true; if (seekIn <= 0) seeking = false; } placeNow = (DWORD)pos; placeOf = (DWORD)len;
    WORD hit = pad.hit; const bool list = tracks.open; if (list) { tracksPad(hit, dt); hit &= XINPUT_GAMEPAD_START; } else if (hit & XINPUT_GAMEPAD_BACK) openTracks(); if (hit) info = 3.5f; static bool lt, rt; const bool l = pad.lt > .5f, r = pad.rt > .5f, back = l && !lt && !list, forth = r && !rt && !list, end = i.state == media_player::ENDED; lt = l; rt = r; if (end && !dark.ever && !dark.sound) { sys::logf("media: the film ended without a picture\n"); refuse(); return; }
    if (hit & XINPUT_GAMEPAD_B || end) { const DWORD at = (DWORD)pos, of = (DWORD)len; sys::logf("media: film closed at %u of %u s%s\n", at, of, end ? ", finished" : ""); shut(); if (went) media_files::leave(filmPath, end || at < 20 || (of && at + of / 20 > of) ? 0 : at); mode = CLOSED; return; }
    if (hit & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_START)) { if (rate) normal(); else player->pause(paused = !paused); }
    if ((back || forth) && !paused && canSeek) { info = 3.5f; rate = forth ? (rate < 0 ? 0 : min(rate + 1, 5)) : (rate > 0 ? 0 : max(rate - 1, -5)); if (!player->speed(rate ? (float)(1 << abs(rate)) * (rate < 0 ? -1 : 1) : 1.0f)) { rate = 1; normal(); } }
    if (hit & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT) && canSeek) { if (!seeking) target = pos; target = max(0.0, min(len - 2, target + (hit & XINPUT_GAMEPAD_DPAD_RIGHT ? 30 : -10))); pos = target; seeking = true; seekIn = .35f; }   // several presses make one jump
    if (seekIn > 0 && (seekIn -= dt) <= 0) { normal(); const bool ok = player->seek(target); sys::logf("media: film to %.1f s%s\n", target, ok ? "" : ", refused"); if (!ok) seeking = false; }
    if (hit & (XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN)) { media_files::volume = max(0, min(100, media_files::volume + (hit & XINPUT_GAMEPAD_DPAD_UP ? 10 : -10))); player->volume(media_files::volume * .01f); }
    if (hit & XINPUT_GAMEPAD_X) fill_ ^= 1;
    const bool shows = player->picture(picture); if (shows) { wide = (int)(picture.w + .5f); high = (int)(picture.h + .5f); } if (tooDark(i, shows, dt)) { refuse(); return; }
    if (shows) { float w, h; sizeOf(picture, w, h); const float u = (float)W / outW, v = (float)H / outH, x = floorf((outW - w) * .5f), y = floorf((outH - h) * .5f); if (!picture.tex) { own = true; ownAt[0] = x; ownAt[1] = y; ownAt[2] = w; ownAt[3] = h; } else { quad(x * u, y * v, (x + w) * u, (y + h) * v, picture.u0, picture.v0, picture.u1, picture.v1, 0xffffffff, 0xffffffff, 0, 1); pics = 1; } }
    if (const char* t = spoken(player->subtitle())) { int n = 1; for (const char* c = t; *c; c++) n += *c == '\n'; float y = (paused || rate || seeking || info > 0 ? 560.0f : 660.0f) - (n - 1) * 40; for (; n--; y += 40) { char l[512], s[300]; const size_t k = strcspn(t, "\n"); strncpy_s(l, t, min(k, sizeof l - 1)); const char* o = shortened(SEMI, 32, l, W - 96, s, sizeof s); text(SEMI, 32, (W - width(SEMI, 32, o)) * .5f, y, o, 0xffffff, 1); t += k + 1; } }
    if (hit & XINPUT_GAMEPAD_Y) { nerds = !nerds; since = 0; shownFrames = newPictures = lateFrames = lateBefore = 0; if (player->watch) player->watch(nerds); } if (nerds) { tick(dt); if (!tracks.open) overlay(dt); } if (tracks.open) drawTracks();
    static float waits; waits = i.state == media_player::BUFFERING && !rate ? waits + dt : 0; if (waits > .4f) info = max(info, .6f);      // the film stands still because it is read: say so
    info -= dt; const bool black = !dark.seen && !dark.sound, stay = paused || rate || seeking || !went || black; const float a = stay ? 1 : sat(info * 2); if (a < .01f) return; char t[64], v[24];
    box(0, 520, W, H, 0, shade(0, .92f * a)); clipped(SEMI, 28, 96, 596, 760, filmName, kText, a); const char* s = !went || (black && !paused && !seeking) ? "Opening" : seeking ? "Finding the place" : paused ? "Paused" : i.state == media_player::BUFFERING && !rate ? "Reading" : ""; if (rate) { sprintf_s(v, "%s x%d", rate < 0 ? "Back" : "Forward", 1 << abs(rate)); s = v; } if (!*s) { sprintf_s(v, "Volume %d%%", media_files::volume); s = v; } text(MEDIUM, 20, 1184 - width(MEDIUM, 20, s), 596, s, kAccent, a);
    const float x0 = 96, x1 = 1184, k = len > 0 ? sat((float)(pos / len)) : 0, x = x0 + (x1 - x0) * k; box(x0, 612, x1, 617, shade(0xffffff, .22f * a), shade(0xffffff, .22f * a)); box(x0, 612, x, 617, shade(kAccent, a), shade(kAccent, a)); if (len > 0) box(x - 3, 607, x + 3, 622, shade(0xffffff, a), shade(0xffffff, a));
    media_files::timeText(t, sizeof t, (DWORD)pos); text(MEDIUM, 20, x0, 642, t, kText, a); if (len > 0) { media_files::timeText(t, sizeof t, (DWORD)len); text(MEDIUM, 20, x1 - width(MEDIUM, 20, t), 642, t, kText, a); } float q = hint(96, 674, "A", rate || paused ? "Play" : "Pause", a); if (canSeek) { q = hint(q, 674, "LT RT", "Fast", a); q = hint(q, 674, "Left Right", "Skip", a); } q = hint(q, 674, "Up Down", "Volume", a); q = hint(q, 674, "X", fill_ ? "Fit" : "Fill", a); q = hint(q, 674, "Y", nerds ? "Hide stats" : "Show stats", a); q = hint(q, 674, "BACK", "Sound, subtitles", a); hint(q, 674, "B", "Stop", a);
}
static void rests(bool on) { if (on == (sys::resting != 0)) return; InterlockedExchange(&sys::resting, on); SetThreadPriority(GetCurrentThread(), on ? THREAD_PRIORITY_HIGHEST : THREAD_PRIORITY_NORMAL); }   // a film: the rest of Jupiter waits, and we draw before anybody else on this hardware thread
static void leave() { rests(false); if (player) { shut(); mode = CLOSED; } media_player::xav::quit(); }                          // render thread, before the program is left
static void checkpoint() { if (InterlockedExchange(&media_tracks::unsaved, 0)) media_files::save(); static DWORD last; if (mode != FILM || GetTickCount() - last < 30000) return; last = GetTickCount(); if (placeNow > 20 && placeNow + 60 < placeOf) media_files::leave(filmPath, placeNow); }   // the console may be switched off during a film

// ---- called by main
// What the film player leaves behind on the device (XMV_DirectX_State_Changes in the SDK manual), put back when a film closes
static void device()
{
    dev->SetRenderState(D3DRS_VIEWPORTENABLE, TRUE); dev->SetRenderState(D3DRS_ZENABLE, TRUE); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW); dev->SetVertexDeclaration(NULL); dev->SetStreamSource(0, NULL, 0, 0); dev->SetVertexShader(NULL); dev->SetPixelShader(NULL);
    for (int i = 0; i < 2; i++) { dev->SetSamplerState(D3DVERTEXTEXTURESAMPLER0 + i, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP); dev->SetSamplerState(D3DVERTEXTEXTURESAMPLER0 + i, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP); }   // a film engine of a plugin decodes with vertex shaders
    for (int i = 0; i < 3; i++) { dev->SetTexture(i, NULL); dev->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP); dev->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP); dev->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_POINT); dev->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_POINT); }
}
static void load(const D3DPRESENT_PARAMETERS* pp)
{
    media_player::params = pp; media_player::rememberCurve();
    const D3DVERTEXELEMENT9 e[] = { { 0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 }, { 0, 16, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0 }, { 0, 20, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1 }, D3DDECL_END() };
    CHECK(dev->CreateVertexDeclaration(e, &decl)); CHECK(dev->CreateVertexShader(g_mediaui_vs, &vs)); CHECK(dev->CreatePixelShader(g_mediaui_ps, &psUi)); CHECK(dev->CreatePixelShader(g_mediaui_pic_ps, &psPic)); stream.create(MAX_VERTS); InitializeCriticalSection(&door); bell = CreateEvent(NULL, FALSE, FALSE, NULL); HANDLE t = CreateThread(NULL, 64 * 1024, reader, NULL, CREATE_SUSPENDED, NULL); XSetThreadProcessor(t, 3); ResumeThread(t); CloseHandle(t);
}
static void update(const Frame& f)                                                       // every frame, also when closed
{
    frameNow++;
    if (request && mode == CLOSED && !leaving()) { mode = request; if (mode == FILM) { rests(true); begin(); } InterlockedExchange(&request, 0); }
    if (mode != FILM) rests(false); if (mode == CLOSED) { if (slotOf[0].mem && !active && !busyRead && !request) { dev->BlockUntilIdle(); Hold hold(door); if (!request) for (int k = 0; k < 3; k++) if (slotOf[k].mem) { XPhysicalFree(slotOf[k].mem); slotOf[k].mem = NULL; } } return; }
    LARGE_INTEGER c0, c1, c2, hz; QueryPerformanceCounter(&c0); if (player && player->before) player->before(); QueryPerformanceCounter(&c1);
    pad.hit = f.pressed; pad.held = f.held; pad.lt = f.lt > 30 ? f.lt / 255.0f : 0; pad.rt = f.rt > 30 ? f.rt / 255.0f : 0; pad.lx = abs(f.lx) > 8000 ? f.lx / 32768.0f : 0; pad.ly = abs(f.ly) > 8000 ? f.ly / 32768.0f : 0;
#ifdef TEST_MEDIA
    { const WORD k = (WORD)InterlockedExchange(&press, 0); pad.hit |= k; if (mode == FILM && k == XINPUT_GAMEPAD_RIGHT_SHOULDER) { pad.rt = 1; } }                 // RB in a film stands for the right trigger
#endif
    own = false; out = stream.lock(); used = pics = 0; if (mode == FILM) film(f.dt); else pictures(f.dt); stream.unlock(); { QueryPerformanceCounter(&c2); QueryPerformanceFrequency(&hz); const float a = (c1.QuadPart - c0.QuadPart) * 1000.0f / hz.QuadPart, b = (c2.QuadPart - c1.QuadPart) * 1000.0f / hz.QuadPart; waitMs += a; waitWorst = max(waitWorst, a); drawMs += b; drawWorst = max(drawWorst, b); timed++; cost.lastWait = a; cost.lastOwn = b; cost.wait += a; cost.own += b; cost.waitMost = max(cost.waitMost, a); cost.ownMost = max(cost.ownMost, b); } if (mode == FILM && frameNow % 30 == 0) media_player::restoreCurve("while a film plays"); if (mode == CLOSED) { used = pics = 0; InterlockedIncrement(&closed); }
}
static void draw(const Frame&)                                                           // the whole picture, into the target the interface normally draws on
{
    dev->SetDepthStencilSurface(NULL); dev->SetRenderTarget(0, postRT); const D3DVIEWPORT9 vp = { 0, 0, outW, outH, 0, 1 }; dev->SetViewport(&vp); dev->Clear(0, NULL, D3DCLEAR_TARGET, 0xff000000, 0, 0); if (own && player) player->draw(ownAt[0], ownAt[1], ownAt[2], ownAt[3]); if (!used) return;
    dev->SetRenderState(D3DRS_VIEWPORTENABLE, TRUE); dev->SetRenderState(D3DRS_ZENABLE, FALSE); dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE); dev->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_ALL); dev->SetRenderState(D3DRS_HALFPIXELOFFSET, TRUE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE); dev->SetRenderState(D3DRS_HIGHPRECISIONBLENDENABLE, TRUE); dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA); dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    dev->SetVertexDeclaration(decl); stream.bind(0); dev->SetVertexShader(vs); dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE); dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    dev->SetPixelShader(psPic); for (int i = 0; i < pics; i++) { dev->SetTexture(0, mode == FILM ? picture.tex : &slotOf[picSlot[i]].tex); dev->DrawPrimitive(D3DPT_QUADLIST, i * 4, 1); }
    if (used > pics * 4) { dev->SetPixelShader(psUi); dev->SetTexture(0, atlas); letters::bind(1, letters::signs); dev->DrawPrimitive(D3DPT_QUADLIST, pics * 4, used / 4 - pics); } dev->SetRenderState(D3DRS_HALFPIXELOFFSET, FALSE); dev->SetTexture(0, NULL); dev->SetTexture(1, NULL); dev->SetStreamSource(0, NULL, 0, 0); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
}
static void present() { if (player && player->after) player->after(); }                  // after the picture was resolved, before Swap
}
