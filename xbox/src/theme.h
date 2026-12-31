// Official themes under the Blades look, as system version 6770 used them. The Guide writes the choice into the profile: ThematicSkin says which package, DashStyle which colouring.
// The package holds up to four pictures, WallPaper1 to WallPaper4, which lie behind the panels of the blades. The marketplace blade never gets one.
#pragma once
namespace theme
{
enum { MOST = 4 }; struct Set { D3DTexture* tex[MOST]; short w[MOST], h[MOST]; int n; };
XAM_PROC(567, DWORD, (ULONGLONG xuid, const char* root, DWORD flags, void* content), openProfile); XAM_PROC(602, DWORD, (const char* root, XOVERLAPPED* o), closeRoot); XAM_PROC(657, HANDLE, (ULONGLONG areas, BOOL internal, DWORD version), listen);
static Set now, next, old; static volatile LONG ready, styled = -1; static int retired; static HANDLE bell; static volatile DWORD who = 255; static games::Content last; static bool lastGood;
static int at(int blade) { static const BYTE k[4][5] = { { 0, 1, 1, 1, 1 }, { 0, 1, 2, 1, 2 }, { 0, 1, 2, 3, 1 }, { 0, 1, 2, 3, 4 } }; return now.n > 0 ? k[now.n - 1][blade] - 1 : -1; }   // the original's own table. -1: no picture there
static void drop(Set& s) { for (int i = 0; i < MOST; i++) if (s.tex[i]) s.tex[i]->Release(); ZeroMemory(&s, sizeof s); }
static const volatile LONG never = 0;                                                    // nobody breaks off the reading
static bool picture(const char* path, Set& s)
{
    media_image::Picture p; if (!media_image::load(path, 1280, 770, p, &never)) return false; D3DTexture* t = NULL; D3DLOCKED_RECT r; bool ok = p.w > 8 && p.h > 8 && SUCCEEDED(dev->CreateTexture(p.w, p.h, 1, 0, D3DFMT_LIN_X8R8G8B8, 0, &t, NULL)) && SUCCEEDED(t->LockRect(0, &r, NULL, 0));
    if (ok) { for (int y = 0; y < p.h; y++) memcpy((BYTE*)r.pBits + y * r.Pitch, p.px + y * p.w, p.w * 4); t->UnlockRect(0); s.tex[s.n] = t; s.w[s.n] = (short)p.w; s.h[s.n++] = (short)p.h; } else if (t) t->Release(); media_image::release(p); return ok;
}
static bool small(const char* path, void* to, DWORD n) { HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) return false; DWORD got = 0; const BOOL ok = ReadFile(h, to, n, &got, NULL); CloseHandle(h); return ok && got == n; }
static bool look(DWORD user)                                                             // false: ask again later, something was busy
{
    static games::Content c; ZeroMemory(&c, sizeof c); DWORD style = 0; const XUID x = user < 4 ? prof::xuidOf(user, 1) : 0;
    if (x) { if (!openProfile || !closeRoot) return true; const DWORD e = openProfile(x, "jthprof", 0, NULL); if (e) { sys::logf("theme: profile %08x\n", e); return false; } if (!small("jthprof:\\ThematicSkin", &c, 324)) ZeroMemory(&c, sizeof c); if (!small("jthprof:\\DashStyle", &style, 4)) style = 0; closeRoot("jthprof", NULL); InterlockedExchange(&styled, style > 2 ? 0 : (LONG)style); }
#ifdef TEST_THEME                                                                        // T<title>_<file name>: this package as if it were chosen; nothing in the profile changes
    #define TEXT2(x) #x
    #define TEXT1(x) TEXT2(x)
    { const char* t = TEXT1(TEST_THEME); ZeroMemory(&c, sizeof c); c.data.dwContentType = 0x30000; memcpy(c.data.szFileName, t + 10, 42); ((DWORD*)&c)[80] = strtoul(t + 1, NULL, 16); }
#endif
    const bool any = c.data.szFileName[0] != 0; if (any && !c.title()) ((DWORD*)&c)[80] = 0xFFFE07D1; if (lastGood && !memcmp((BYTE*)&c + 4, (BYTE*)&last + 4, 320)) return true; Set s; ZeroMemory(&s, sizeof s); bool found = !any;
    if (any && games::XamContentCreateDeviceEnumerator && games::XamContentCreateInternal)
    {
        static XDEVICE_DATA d[16]; HANDLE e; DWORD size, n = 0; if (!games::XamContentCreateDeviceEnumerator(0xffffffff, 0, 10, &size, &e)) { XEnumerate(e, d, sizeof d, &n, NULL); CloseHandle(e); }
        for (DWORD i = 0; i < n && !found; i++)
        {
            c.data.DeviceID = d[i].DeviceID; const DWORD r = games::XamContentCreateInternal("jtheme", &c, XCONTENTFLAG_OPENEXISTING, NULL, NULL, 0, 0, NULL); if (r) { sys::logf("theme: device %u, %08x\n", d[i].DeviceID, r); continue; } found = true;
            for (int k = 1; k <= MOST; k++) { char p[40]; sprintf_s(p, "jtheme:\\WallPaper%d", k); MEMORYSTATUS m; m.dwLength = sizeof m; GlobalMemoryStatus(&m); if (m.dwAvailPhys < 40u << 20 || !picture(p, s)) break; } closeRoot("jtheme", NULL);
        }
    }
    last = c; lastGood = found; sys::logf("theme: '%.41s', style %u, %d pictures\n", c.data.szFileName, style, s.n);
    while (ready) Sleep(20); next = s; __lwsync(); InterlockedExchange(&ready, 1); return found;
}
static DWORD WINAPI run(void*) { for (;;) { WaitForSingleObject(bell, INFINITE); for (int i = 0; i < 4 && !look(who); i++) Sleep(1500); } }
static void frame(bool on)                                                               // render thread, once a frame. on: a Blades look is worn
{
    if (retired && !--retired) drop(old);
    if (!bell) { if (!on) return; bell = CreateEvent(NULL, FALSE, FALSE, NULL); DWORD id; if (HANDLE t = CreateThread(NULL, 128 << 10, run, NULL, CREATE_SUSPENDED, &id)) { XSetThreadProcessor(t, 5); SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); ResumeThread(t); CloseHandle(t); } }
    static HANDLE ear; static DWORD due, user = 254; static bool heard; const DWORD t = GetTickCount(); if (!heard) { heard = true; ear = listen ? listen(XNOTIFY_SYSTEM, TRUE, 10) : NULL; }
    DWORD id; ULONG_PTR v; while (ear && ear != INVALID_HANDLE_VALUE && XNotifyGetNext(ear, 0, &id, &v)) if (id == 0x8000000F || id == XN_SYS_SIGNINCHANGED || id == XN_SYS_STORAGEDEVICESCHANGED || id == XN_SYS_UI && !v) due = t + (id == 0x8000000F ? 200 : 700) | 1;   // the first is what the Guide sends when a theme was chosen; also after it closed, in case that was missed
    if (user != prof::user) { user = prof::user; due = t | 1; } if (on && due && (int)(t - due) >= 0) { due = 0; who = user; SetEvent(bell); }
    if (ready && !retired) { old = now; retired = 6; now = next; __lwsync(); ready = 0; }          // the old ones may still be in a frame the GPU draws
    const LONG s = styled; if (s >= 0 && s != settings::now.style) { const bool first = settings::now.style == 3; settings::now.style = (int)s; if (!first && settings::now.skin > 0) settings::now.skin = 1 + (int)s; settings::save(); }   // chosen in the Guide since the last time; the first time only writes down what is there
}
}
