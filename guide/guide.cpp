// guide.xex: puts the Guide of system version 6770 ("Blades") in the place of the one in memory. Jupiter loads it when a Blades look is chosen and the files are there; it stays loaded while games run.
// Nothing of the old system is in here: its programs and pages are read from media\\guide beside this file. Each user makes them from their own copy (guide\\README.md); without them nothing happens.
// Nothing in the flash changes: a restart brings the console's own back. Addresses are those of xam 17559 and are checked first.
#include <xtl.h>
#include <xui.h>
#include <xgraphics.h>
extern "C" {
    extern char* ExLoadedImageName;
    LONG XexLoadImage(const char* name, DWORD kind, DWORD version, HANDLE* module); LONG XexUnloadImage(HANDLE module); DWORD WINAPI XexGetModuleHandle(const char* name, HANDLE* module); DWORD WINAPI XexGetProcedureAddress(HANDLE module, DWORD ordinal, void** address);
    LONG ExCreateThread(HANDLE* thread, DWORD stack, DWORD* id, void* startup, LPTHREAD_START_ROUTINE start, void* parameter, DWORD flags); LONG KeDelayExecutionThread(CHAR mode, BOOLEAN alertable, LARGE_INTEGER* interval); LONG NtClose(HANDLE h); ULONG DbgPrint(const char* format, ...); void* RtlImageXexHeaderField(void* header, DWORD key);
}
static char HERE[200];                                                                    // our folder with the files of the old system, ending in a backslash
static HRESULT (*loadVisual)(LPCWSTR, LPCWSTR); static void (*freeVisuals)(LPCWSTR); static HRESULT (*locator)(HANDLE, LPCWSTR, LPCWSTR, LPWSTR, DWORD); static BOOL (*uiActive)();
struct Name { WORD length, room; const char* text; };
struct Which { HANDLE root; Name* name; DWORD flags; }; struct Answer { LONG status; DWORD bytes; };
extern "C" { LONG NtCreateFile(HANDLE* h, DWORD access, Which* w, Answer* a, LARGE_INTEGER* size, DWORD attributes, DWORD share, DWORD how, DWORD options); LONG NtReadFile(HANDLE h, HANDLE event, void* call, void* context, Answer* a, void* to, DWORD bytes, LARGE_INTEGER* at); LONG NtWriteFile(HANDLE h, HANDLE event, void* call, void* context, Answer* a, const void* from, DWORD bytes, LARGE_INTEGER* at); void* ExAllocatePool(DWORD bytes); void ExFreePool(void* p); BOOL MmIsAddressValid(void* p); }
__declspec(align(16)) static DWORD skinPack[0xD000], hudPack[0x9000], xamPack[0x4000], cardPack[0x2000], sharedPack[0xD000]; static DWORD skinBytes, hudBytes, xamBytes, cardBytes, sharedBytes;   // the packages of pages that are used all the time
static DWORD bring(const char* file, void* to, DWORD room)                                // a package into memory; 0: missing, too large or not a package
{
    char path[256]; int n = 0; for (const char* c = HERE; *c; c++) path[n++] = *c; for (const char* c = file; *c; c++) path[n++] = *c; path[n] = 0; Name name = { (WORD)n, (WORD)(n + 1), path }; Which w = { NULL, &name, 0x40 }; Answer a = { 0, 0 }; HANDLE h = NULL;
    if (NtCreateFile(&h, GENERIC_READ | SYNCHRONIZE, &w, &a, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, 1, 0x60) < 0) return 0; LARGE_INTEGER at; at.QuadPart = 0; a.bytes = 0; const LONG r = NtReadFile(h, NULL, NULL, NULL, &a, to, room, &at); NtClose(h);
    return r >= 0 && a.bytes > 22 && ((DWORD*)to)[0] == 0x5855495a && ((DWORD*)to)[1] == 3 && ((DWORD*)to)[2] <= a.bytes ? a.bytes : 0;
}
static bool present(const char* file)                                                    // is it there
{
    char path[256]; int n = 0; for (const char* c = HERE; *c; c++) path[n++] = *c; for (const char* c = file; *c; c++) path[n++] = *c; path[n] = 0; Name name = { (WORD)n, (WORD)(n + 1), path }; Which w = { NULL, &name, 0x40 }; Answer a = { 0, 0 }; HANDLE h = NULL;
    if (NtCreateFile(&h, GENERIC_READ | SYNCHRONIZE, &w, &a, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, 1, 0x60) < 0) return false; NtClose(h); return true;
}
static volatile LONG done; static HRESULT result[4]; static HANDLE skin, hud;
static void nap(int ms) { LARGE_INTEGER t; t.QuadPart = -10000LL * ms; KeDelayExecutionThread(0, FALSE, &t); }
extern "C" LONG ObCreateSymbolicLink(Name* link, Name* device);
static void placeFor(const WCHAR* file, WCHAR* out);
struct Seen { DWORD magic, count, msg[2][32]; DWORD names; WCHAR name[12][64]; DWORD test[32]; }; static volatile Seen seen = { 0x47554944 };   // for getmem: what xam said to the Guide and what it answered, and the places it asked for
static void note(const WCHAR* o) { const DWORD k = seen.names++ % 12; int i = 0; for (; o[i] && i < 63; i++) seen.name[k][i] = o[i]; seen.name[k][i] = 0; }
static void tests()                                                                      // right after the first page failed: which part of it does
{
    static bool once; if (once) return; once = true; volatile DWORD* t = seen.test; HANDLE xam = NULL; HRESULT (*make)(LPCWSTR, HXUIOBJ*); HRESULT (*scene)(LPCWSTR, LPCWSTR, void*, HXUIOBJ*); void* (*find)(LPCWSTR); XexGetModuleHandle("xam.xex", &xam); XexGetProcedureAddress(xam, 805, (void**)&make); XexGetProcedureAddress(xam, 855, (void**)&scene); XexGetProcedureAddress(xam, 826, (void**)&find);
    static const WCHAR* const c[] = { L"XuiScene", L"XuiNavButton", L"XuiImage", L"XuiGroup", L"XuiText", L"GameBannerButton", L"MainMenuSignedOutScene", L"MainMenuSignedInScene" }; for (int i = 0; i < 8; i++) { HXUIOBJ o = NULL; t[i] = find(c[i]) ? 1 : 0; t[8 + i] = make(c[i], &o); }
    static const WCHAR* const p[] = { L"MainMenuSignedOut.xur", L"MainMenuSignedIn.xur", L"Options.xur", L"ColorSelect.xur" }; WCHAR s[128], all[160]; for (int i = 0; i < 4; i++) { placeFor(p[i], all); DWORD* d = NULL; t[16 + i] = ((HRESULT (*)(const WCHAR*, DWORD**))0x817E0C10)(all, &d); placeFor(L"", s); HXUIOBJ o = NULL; t[20 + i] = scene(s, p[i], NULL, &o); } t[31] = 0x600D;
}
static void words(BYTE* to, const BYTE* from, int most) { WCHAR* o = (WCHAR*)to; const WCHAR* i = (const WCHAR*)from; int n = 0; for (; n < most - 1 && i[n]; n++) o[n] = i[n]; o[n] = 0; }
static DWORD* wipe(DWORD* p, int n) { for (int i = 0; i < n; i++) p[i] = 0; return p; }
static DWORD boxed[204];
static const DWORD* box(const DWORD* p)
{
    DWORD* o = wipe(boxed, 204); const BYTE* s = (const BYTE*)p; BYTE* d = (BYTE*)o; if (p[2] != 1) { for (int i = 0; i < 131; i++) o[i] = p[i + 1]; o[1] = p[2] + 1; return o; }
    o[0] = p[1]; o[1] = 2; words(d + 8, s + 0xC, 32); words(d + 0x48, s + 0x62, 256); o[0x248 / 4] = p[0x364 / 4]; for (int i = 0; i < 3; i++) words(d + 0x24C + i * 64, s + 0x368 + i * 86, 32); for (int i = 0; i < 4; i++) o[0x30C / 4 + i] = p[0x46C / 4 + i]; return o;
}
static void dressHud();
static int hear(int m, DWORD* a, int b) { DWORD mine[5]; if (m == (int)0x80000004 && a[0] & 1 && a[1]) { for (int i = 0; i < 5; i++) mine[i] = a[i]; mine[1] = (DWORD)box((const DWORD*)a[1]); a = mine; } const int r = ((int (*)(int, DWORD*, int))0x913E4000)(m, a, b); if (m != (int)0x80000009 && m != (int)0x8000000A) dressHud(); if (m == (int)0x80000008 && r < 0) tests(); const DWORD k = seen.count; if (m != (int)0x80000009 && m != (int)0x8000000A || r < 0) if (k < 32) { seen.msg[0][k] = m; seen.msg[1][k] = r; seen.count++; } return r; }
static int hex(WCHAR* o, int n, DWORD v) { bool on = false; for (int i = 28; i >= 0; i -= 4) { const int d = v >> i & 15; if (d || on || !i) { o[n++] = (WCHAR)(d < 10 ? '0' + d : 'A' + d - 10); on = true; } } return n; }
static int add(WCHAR* o, int n, const WCHAR* s) { while (s && *s && n < 250) o[n++] = *s++; return n; }
static HRESULT (*tellXui)(HXUIOBJ, XUIMessage*); static HXUIOBJ (*outer)(HXUIOBJ); static HRESULT (*child)(HXUIOBJ, LPCWSTR, HXUIOBJ*);
extern "C" HRESULT APIENTRY XuiSendMessage(HXUIOBJ o, XUIMessage* m) { return tellXui(o, m); } extern "C" HXUIOBJ APIENTRY XuiGetOuter(HXUIOBJ o) { return outer ? outer(o) : o; }   // what the SDK's small functions are made of
static void dress(DWORD user);
static int hints(void** scene, const WCHAR** word)                                        // in the place of xam's own row of button hints: the four of the old frame, each at its own place. word: for A, B, X and Y
{
    static const WCHAR* const id[] = { L"Legend_A", L"Legend_B", L"Legend_X", L"Legend_Y" }; dress(255); for (int i = 0; i < 4; i++) { HXUIOBJ o = NULL; if (FAILED(child((HXUIOBJ)scene[2], id[i], &o)) || !o) continue; const bool on = word[i] && *word[i]; XuiControlSetText(o, on ? word[i] : L""); XuiControlSetEnable(o, on); } return 0;
}
static int settled(const DWORD* scene) { return !(scene[18] & 3); }                      // a page is through with its movement when it is, whatever the pages inside it do: the rule the old programs were written for
static DWORD (*nextProfile)(HANDLE, DWORD, void*, XOVERLAPPED*);
static int search(BYTE* p)                                                               // in the place of the old Guide's step through the profiles: it began again for ever at any error but one
{
    XOVERLAPPED** at = (XOVERLAPPED**)(p + 492); if (XOVERLAPPED* o = *at) { if (o->InternalLow == 997) return 1; const DWORD e = XGetOverlappedExtendedError(o); seen.test[31] = e; if (e) { *at = NULL; return 0; } ++*(DWORD*)(p + 500); }
    XOVERLAPPED* o = (XOVERLAPPED*)(p + 464); for (int i = 0; i < 28; i++) p[464 + i] = 0; *at = o; const DWORD r = nextProfile(*(HANDLE*)(p + 496), 0, p + 72, o); if (r != 997) { seen.test[28] = r; return 0x80004005; } return 1;
}
static void once(DWORD who, DWORD* m) { const DWORD v = who | (m[1] & 0xffff) << 8 | (m[4] && (m[1] == 29 || m[1] == 30 || m[1] == 39) ? *(DWORD*)m[4] & 0xff : 0); for (int i = 0; i < 28; i++) { if (seen.test[i] == v) return; if (!seen.test[i]) { seen.test[i] = v; return; } } }
static int told(BYTE* p, DWORD* m)                                                       // the messages of the signed-out page, written down and passed on
{
    const DWORD k = m[1]; DWORD* d = (DWORD*)m[4]; const DWORD first = d && k != 19 ? *d : 0; once(0x1000000, m); seen.test[29]++;
    #define DO(at, ...) ((int (*)(...))at)(__VA_ARGS__)
    switch (k) { case 14: return first == 1 ? DO(0x913EAAD0, p, d[1], m + 2) : 0; case 19: return DO(0x913EAA30, p); case 29: if (first == 2 || first == 4) *(DWORD*)(p + 60) = 0; return 0; case 30: return DO(0x913EAF98, p, d); case 39: return DO(0x913EAD18, p, d, m + 2); case 2028: return DO(0x913EB168, p, d, m + 2); } return 0;
}
static int toldIn(BYTE* p, DWORD* m)                                                     // the same for the page of someone signed in
{
    const DWORD k = m[1]; DWORD* d = (DWORD*)m[4]; const DWORD first = d && k != 19 ? *d : 0; once(0x2000000, m); seen.test[30]++;
    switch (k)
    {
    case 19: return DO(0x913E9A00, p);
    case 14: if (first == 1) return DO(0x913E9B70, p, d[1], m + 2); if (first == 2) { void* o = NULL; static HRESULT (*from)(HXUIOBJ, void**); if (!from) { HANDLE x = NULL; XexGetModuleHandle("xam.xex", &x); XexGetProcedureAddress(x, 838, (void**)&from); } if (from && SUCCEEDED(from(*(HXUIOBJ*)(p + 48), &o)) && o) DO(0x913F46F0, o); } return 0;
    case 39: return DO(0x913E9540, p, d, m + 2); case 29: if (first == 2 || first == 4) *(DWORD*)(p + 76) = 0; return 0; case 30: return DO(0x913E9F88, p, d); case 2028: return DO(0x913EA0D0, p, d, m + 2);
    case 26: { DWORD* o = *(DWORD**)(p + 72); if (o) DO((*(DWORD**)o)[8], o); return 0; }
    } return 0;
}
static bool holds(const DWORD* pack, const WCHAR* file)                                     // is this file in one of our packages
{
    const BYTE* b = (const BYTE*)pack; const int n = b[20] << 8 | b[21]; const BYTE* p = b + 22; for (int i = 0; i < n; i++) { const int l = p[8]; int k = 0; for (; k < l; k++) { WCHAR c = file[k], d = p[9 + k]; if (c >= 'A' && c <= 'Z') c += 32; if (d >= 'A' && d <= 'Z') d += 32; if (c == '\\') c = '/'; if (c != d) break; } if (k == l && !file[l]) return true; p += 9 + l; } return false;
}
static bool isName(const WCHAR* a, const char* b) { while (a && *a && *a == *b) { a++; b++; } return a && !*a && !*b; }
static const char* ours(HANDLE h);                                                     // the name of one of the old programs
static DWORD place(HANDLE h, const WCHAR* name, const WCHAR* file, WCHAR* out, DWORD cap)   // in the place of XamBuildResourceLocator: the pages of the old Guide come from here, in the form this system reads
{
    WCHAR o[256]; int n = 0; const DWORD* old = !h || !file || !*file ? NULL : isName(name, "shrdres") && holds(sharedPack, file) ? sharedPack : isName(name, "xam") && holds(xamPack, file) ? xamPack : isName(name, "gamercrd") && holds(cardPack, file) ? cardPack : NULL;
    if (old) { n = add(o, n, L"memory://"); n = hex(o, n, (DWORD)old); o[n++] = ','; n = hex(o, n, old == xamPack ? xamBytes : old == cardPack ? cardBytes : sharedBytes); } else if (const char* a = ours(h)) { n = add(o, n, L"file://blades:/"); for (; *a; a++) o[n++] = *a; n = add(o, n, L".xzp"); } else if (h && h == hud) { n = add(o, n, L"memory://"); n = hex(o, n, (DWORD)hudPack); o[n++] = ','; n = hex(o, n, hudBytes); } else if (h) { n = add(o, n, L"section://"); n = hex(o, n, (DWORD)h); o[n++] = ','; n = add(o, n, name); } else { n = add(o, n, L"file://media:/"); n = add(o, n, name); n = add(o, n, L".xzp"); }
    o[n++] = '#'; n = add(o, n, file); o[n] = 0; if ((DWORD)n >= cap) { if (cap) out[0] = 0; return 0x80004005; } for (int i = 0; i <= n; i++) out[i] = o[i]; note(o); return 0;
}
static DWORD placeToo(int which, HANDLE h, const WCHAR* name, const WCHAR* file, WCHAR* out, DWORD cap)   // and of XamBuildDynamicResourceLocator, which the old Guide uses for most of them
{
    if (!h || h == hud || ours(h) || which == -1) return place(h, name, file, out, cap);
    WCHAR o[256]; int n = add(o, 0, L"section://@"); n = hex(o, n, (DWORD)which); o[n++] = ','; n = add(o, n, name); o[n++] = '#'; n = add(o, n, file); o[n] = 0; if ((DWORD)n >= cap) { if (cap) out[0] = 0; return 0x80004005; } for (int i = 0; i <= n; i++) out[i] = o[i]; return 0;
}
static void placeFor(const WCHAR* file, WCHAR* out) { place(hud, L"hud", file, out, 128); }
static DWORD turned[414];
static DWORD* fresh(int n) { return wipe(turned, n); }
static const DWORD* oneLess(const DWORD* p) { DWORD* o = fresh(8); for (int i = 0; i < 4; i++) o[i] = p[i + 1]; return o; }                                    // sign in
static const DWORD* friends(const DWORD* p) { DWORD* o = fresh(414); for (int i = 0; i < 404; i++) o[i < 4 ? i : i + 2] = p[i]; return o; }
static const DWORD* same(const DWORD* p) { return p; }                                                                                          // profile, feedback
static const DWORD* keys(const DWORD* p) { DWORD* o = fresh(9); for (int i = 0; i < 8; i++) o[i < 3 ? i : i + 1] = p[i]; return o; }
static const DWORD* create(const DWORD* p) { DWORD* o = fresh(8); o[0] = p[0]; o[1] = p[1] == 1 || p[1] == 11 || p[1] == 14 ? 1 : 0; return o; }   // why it was opened: 6770 knows 0, a new profile, and else Xbox LIVE for the one signed in; 5 (new profile, from a program) left it empty
static const DWORD* device(const DWORD* p) { DWORD* o = fresh(8); for (int i = 0; i < 3; i++) o[i] = p[i + 1]; for (int i = 4; i < 8; i++) o[i] = p[i]; return o; }
static const DWORD* voice(const DWORD* p) { DWORD* o = fresh(12); for (int i = 0; i < 9; i++) o[i] = p[i]; o[9] = p[10]; o[10] = p[11]; o[11] = p[12]; return o; }
static const DWORD* chat(const DWORD* p) { DWORD* o = fresh(3); o[0] = p[0]; o[1] = p[1]; return o; }
typedef int (*Proc)(int, DWORD*, int); static struct App { const char *now, *old; const DWORD* (*turn)(const DWORD*); HANDLE h; Proc proc; int loads, last; } app[] = { { "signin.xex", "signin", oneLess }, { "Guide.Friends.xex", "friends", friends }, { "gamerprofile.xex", "gamerprofile", same }, { "vk.xex", "vk", keys }, { "createprofile.xex", "createprofile", create }, { "deviceselector.xex", "deviceselector", device }, { "Guide.PlayerFeedback.xex", "feedback", same }, { "Guide.Voicemail.xex", "voicemail", voice }, { "Guide.ChatAndMessenger.xex", "quickchat", chat }, { "minimediaplayer.xex", "minimediaplayer", same } }; enum { APPS = sizeof app / sizeof *app };
static const char* ours(HANDLE h) { for (int i = 0; h && i < APPS; i++) if (app[i].h == h) return app[i].old; return NULL; }
static App* appNamed(const char* n) { for (int i = 0; i < APPS; i++) { int k = 0; while (n[k] && n[k] == app[i].now[k]) k++; if (!n[k] && !app[i].now[k]) return &app[i]; } return NULL; }
static int say(int i, int m, DWORD* a, int b)
{
    App& p = app[i]; DWORD mine[5]; if (m == (int)0x80000004 && a[0] & 1 && a[1]) { for (int k = 0; k < 5; k++) mine[k] = a[k]; mine[1] = (DWORD)p.turn((const DWORD*)a[1]); a = mine; } const int r = p.proc(m, a, b); if (m != (int)0x80000009 && m != (int)0x8000000A || r < 0) DbgPrint("GUIDE %s %08X -> %08X\n", p.old, m, r); const DWORD k = seen.count; if ((m != (int)0x80000009 && m != (int)0x8000000A || r < 0) && k < 32) { seen.msg[0][k] = m | (i + 1) << 16; seen.msg[1][k] = r; seen.count++; } return r;
}
template <int I> static int heard(int m, DWORD* a, int b) { return say(I, m, a, b); }
static const Proc hears[APPS] = { heard<0>, heard<1>, heard<2>, heard<3>, heard<4>, heard<5>, heard<6>, heard<7>, heard<8>, heard<9> };
static void modern(HANDLE h) { DWORD* id = (DWORD*)RtlImageXexHeaderField(*(void**)((BYTE*)h + 0x58), 0x40006); if (id) id[1] = id[2] = 0x20449700; }
static void jump(DWORD at, void* to) { volatile DWORD* p = (volatile DWORD*)at; const DWORD t = (DWORD)to; p[1] = 0x616b0000 | (t & 0xffff); p[2] = 0x7d6903a6; p[3] = 0x4e800420; p[0] = 0x3d600000 | t >> 16; __dcbst(0, (void*)at); __sync(); __emit(0x4c00012c); }
#ifdef TRACE
typedef int (*Handler)(void*, DWORD*, void*); static struct Traced { Handler to; const WCHAR* name; } traced[96]; static int tracedOnes;
static int follow(int i, void* h, DWORD* m, void* self) { const int r = traced[i].to(h, m, self); if (r < 0 && r != (int)0x80004003) DbgPrint("GUIDE %S message %d -> %08X\n", traced[i].name, m[1], r); return r; } // several classes share one handler: the name belongs to the registration
template <int I> struct Fill { static int go(void* h, DWORD* m, void* self) { return follow(I, h, m, self); } static void in(Handler* t) { t[I] = go; Fill<I - 1>::in(t); } }; template <> struct Fill<-1> { static void in(Handler*) {} };
static int (*realScene)(const WCHAR*, const WCHAR*, void*, void**), (*realFirst)(void*, void*, int);
static int sceneSaid(const WCHAR* a, const WCHAR* b, void* c, void** d) { const int r = realScene(a, b, c, d); DbgPrint("GUIDE scene %S%S -> %08X\n", a ? a : L"", b ? b : L"", r); return r; }
static int firstSaid(void* a, void* b, int c) { const int r = realFirst(a, b, c); DbgPrint("GUIDE first page -> %08X\n", r); return r; }
#endif
static void* xamCall(DWORD n);
// The picture behind the Guide, which belongs to a theme: 6770 kept it for each user among the tiles of the profile (its number 450), here it is a file beside the pages, named after the profile
static BYTE* tile; static DWORD tileBytes; static ULONGLONG tileOf; static bool tileNew; static HXUIOBJ tiled[2]; static DWORD tileUser = 255;
static ULONGLONG whoIs(DWORD user) { static int (*f)(DWORD, DWORD, ULONGLONG*); if (!f) f = (int (*)(DWORD, DWORD, ULONGLONG*))xamCall(522); ULONGLONG x = 0; return user < 4 && f(user, 1, &x) >= 0 ? x : 0; }
static HANDLE tileFile(ULONGLONG who, bool write)
{
    char path[256]; int n = 0; for (const char* c = HERE; *c; c++) path[n++] = *c; for (const char* c = "tile_"; *c; c++) path[n++] = *c; for (int i = 60; i >= 0; i -= 4) path[n++] = "0123456789ABCDEF"[(int)(who >> i) & 15]; for (const char* c = ".bin"; *c; c++) path[n++] = *c; path[n] = 0;
    Name name = { (WORD)n, (WORD)(n + 1), path }; Which w = { NULL, &name, 0x40 }; Answer a = { 0, 0 }; HANDLE h = NULL; return NtCreateFile(&h, (write ? GENERIC_WRITE : GENERIC_READ) | SYNCHRONIZE, &w, &a, NULL, FILE_ATTRIBUTE_NORMAL, write ? 0 : FILE_SHARE_READ, write ? 5 : 1, 0x60) < 0 ? NULL : h;
}
static void newTile(BYTE* p, DWORD n) { static BYTE* before; if (before) ExFreePool(before); before = tile; tile = p; tileBytes = p ? n : 0; tileNew = true; }   // the one before stays a little longer: it may still be on screen
static void readTile(ULONGLONG who)                                                      // a file is its length and then the picture, or the four bytes of a colour
{
    tileOf = who; BYTE* p = NULL; DWORD n = 0; if (HANDLE h = who ? tileFile(who, false) : NULL) { Answer a = { 0, 0 }; LARGE_INTEGER at; at.QuadPart = 0; if (NtReadFile(h, NULL, NULL, NULL, &a, &n, 4, &at) >= 0 && a.bytes == 4 && n >= 4 && n <= 2 << 20 && (p = (BYTE*)ExAllocatePool(n)) != NULL) { at.QuadPart = 4; if (NtReadFile(h, NULL, NULL, NULL, &a, p, n, &at) < 0 || a.bytes != n) { ExFreePool(p); p = NULL; } } NtClose(h); }
    newTile(p, n);
}
static void dress(DWORD user)                                                            // in the thread of the Guide's pages
{
    if (user < 4) tileUser = user; const ULONGLONG who = whoIs(tileUser); if (who != tileOf) readTile(who); void* frame = *(void**)0x81AA2160; if (!frame || FAILED(result[0])) return;
    static HRESULT (*below)(HXUIOBJ, LPCWSTR, HXUIOBJ*, int), (*visualOf)(HXUIOBJ, HXUIOBJ*), (*attach)(HXUIOBJ), (*texture)(HXUIOBJ, LPCWSTR), (*solid)(HXUIOBJ, int, DWORD, void*, int, float, const float*, const float*);
    if (!solid) { below = (HRESULT (*)(HXUIOBJ, LPCWSTR, HXUIOBJ*, int))xamCall(2111); visualOf = (HRESULT (*)(HXUIOBJ, HXUIOBJ*))xamCall(917); attach = (HRESULT (*)(HXUIOBJ))xamCall(906); texture = (HRESULT (*)(HXUIOBJ, LPCWSTR))xamCall(912); solid = (HRESULT (*)(HXUIOBJ, int, DWORD, void*, int, float, const float*, const float*))xamCall(910); }
    static const WCHAR* const id[2] = { L"graphic-base", L"graphic-base-error" }; for (int i = 0; i < 2; i++)
    {
        HXUIOBJ c = NULL, v = NULL, o = NULL; if (FAILED(below(((HXUIOBJ*)frame)[2], id[i], &c, 0)) || !c) continue; visualOf(c, &v); if (!v) { attach(c); visualOf(c, &v); } if (!v || FAILED(child(v, L"background", &o)) || !o || o == tiled[i] && !tileNew) continue;
        HRESULT r; if (tile && tileBytes == 4) { const float one[2] = { 1, 1 }, zero[2] = { 0, 0 }; r = solid(o, 1, *(DWORD*)tile, NULL, 0, 0, one, zero); }
        else
        {
            WCHAR s[96]; int n = add(s, 0, L"memory://"); n = hex(s, n, tile ? (DWORD)tile : (DWORD)skinPack); s[n++] = ','; n = hex(s, n, tile ? tileBytes : skinBytes); if (!tile) n = add(s, n, L"#glass.png"); s[n] = 0; r = texture(o, s);
            BYTE* own = NULL; ((void (*)(HXUIOBJ, DWORD, BYTE**))0x817AE650)(o, *(DWORD*)0x81AC81F8, &own); if (own) *(DWORD*)(own + 156) = 4;   // it may have been one colour: back to a picture, the number has no function of its own
        }
        tiled[i] = o; DbgPrint("GUIDE background %d, user %d, %d bytes -> %08X\n", i, tileUser, tileBytes, r);
    }
    tileNew = false;
}
static void dressHud() { const DWORD at = 0x913F86E0; if (!hud || !MmIsAddressValid((void*)at)) return; const DWORD p = *(DWORD*)at; if (p && MmIsAddressValid((void*)(p + 72))) dress(*(DWORD*)(p + 72)); }   // for the user who opened the Guide
static int background(DWORD user, int, const DWORD* p)                                   // number 450 of 6770. What: 0 the look's own, 5 the place of a picture, 6 a colour
{
    const ULONGLONG who = whoIs(user); if (!p || user > 3) return 0x80070057; BYTE* b = NULL; DWORD n = 0;
    if (p[0] == 5) { static HRESULT (*all)(LPCWSTR, BYTE**, UINT*); static void (*let)(void*); if (!all) { all = (HRESULT (*)(LPCWSTR, BYTE**, UINT*))xamCall(914); let = (void (*)(void*))xamCall(874); } BYTE* t = NULL; UINT l = 0; const HRESULT r = all((LPCWSTR)p[1], &t, &l); if (FAILED(r)) return r; if (t && l > 4 && l <= 2 << 20 && (b = (BYTE*)ExAllocatePool(l)) != NULL) for (n = 0; n < l; n++) b[n] = t[n]; if (t) let(t); if (!b) return 0x8007000E; }
    else if (p[0] == 6) { if ((b = (BYTE*)ExAllocatePool(4)) == NULL) return 0x8007000E; *(DWORD*)b = p[1]; n = 4; } else if (p[0]) return 0x80070057;
    if (who) if (HANDLE h = tileFile(who, true)) { Answer a = { 0, 0 }; LARGE_INTEGER at; at.QuadPart = 0; if (b) { NtWriteFile(h, NULL, NULL, NULL, &a, &n, 4, &at); at.QuadPart = 4; NtWriteFile(h, NULL, NULL, NULL, &a, b, n, &at); } NtClose(h); }   // empty: the look's own
    tileOf = who; newTile(b, n); dress(user); return 0;
}
static int none() { return 0; } static int failed() { return 0x80004005; }
static void* xamCall(DWORD n) { HANDLE x = NULL; void* f = NULL; XexGetModuleHandle("xam.xex", &x); XexGetProcedureAddress(x, n, &f); return f; }
static bool setting(DWORD user, DWORD id, DWORD* value)                                 // one number out of the profile, as 6770 read it
{
    struct { DWORD count, at; DWORD from, pad; BYTE who[8]; DWORD id, pad2; BYTE kind; BYTE pad3[7]; DWORD value, pad4; } b; DWORD size = sizeof b; for (DWORD i = 0; i < sizeof b / 4; i++) ((DWORD*)&b)[i] = 0;
    static int (*read)(DWORD, DWORD, DWORD, void*, DWORD, DWORD*, DWORD*, void*, void*); if (!read) read = (int (*)(DWORD, DWORD, DWORD, void*, DWORD, DWORD*, DWORD*, void*, void*))xamCall(537);
    if (!read || read(0xFFFE07D1, user, 0, NULL, 1, &id, &size, &b, NULL) || b.count != 1 || b.id != id || !b.from || b.from == 3 || b.kind != 1) return false; *value = b.value; return true;
}
static BYTE showing[4];                                                                  // friends from Messenger in the list: 0 not read yet, 1 no, 2 yes
static int showsMessenger(DWORD user) { if (user > 3) return 0; if (!showing[user]) { DWORD v = 0; showing[user] = setting(user, 0x1004003E, &v) && v & 1 ? 2 : 1; } return showing[user] == 2; }
static int showMessenger(DWORD user, DWORD on)
{
    if (user > 3) return 0x80070057; int r = 0; if (showing[user] != (on ? 2 : 1)) { DWORD w[10]; wipe(w, 10); w[2] = user; w[4] = 0x1004003E; ((BYTE*)w)[24] = 1; w[8] = on; static int (*write)(DWORD, DWORD, DWORD, void*, void*); if (!write) write = (int (*)(DWORD, DWORD, DWORD, void*, void*))xamCall(538); if (write) r = write(0xFFFE07D1, user, 1, w, NULL); } showing[user] = on ? 2 : 1; return r;
}
static int savesMessenger(DWORD user, DWORD* on) { return setting(user, 0x1004003D, on) ? 0 : 0x80004005; }
static DWORD dashContext(ULONGLONG* session, BYTE* key) { static DWORD (*now)(); if (!now) now = (DWORD (*)())xamCall(461); if (session) *session = 0; for (int i = 0; key && i < 16; i++) key[i] = 0; return now ? now() : 0; }
static int noMessenger() { return 5; }                                                  // "not allowed", what 6770 said to someone without the service; the service itself is gone
static int messenger(DWORD app, DWORD m, DWORD* p, DWORD, XOVERLAPPED* later)          // the part of xam (F7) that spoke with Messenger is gone with its service; the answers are those for someone who has never set it up
{
    if (app != 0xF7) return 0x80004005; const bool asks = m == 0x20001A || m == 0x200002 || m == 0x20001F || m == 0x20001C;
    if (!asks || later || !p) return 0x80004005; if (p[1] > 0xffff) *(DWORD*)p[1] = 0; if ((m == 0x20001A || m == 0x200002) && p[2] > 0xffff) *(DWORD*)p[2] = 0; return 0;
}
static int dateText(DWORD, ULONGLONG when, WCHAR* out, DWORD room) { static int (*f)(ULONGLONG, WCHAR*, DWORD); if (!f) f = (int (*)(ULONGLONG, WCHAR*, DWORD))xamCall(488); return f(when, out, room); }   // these lost their first parameter (the user) or got one more since 6770; called the old way the text would land at any address
static int timeText(DWORD, ULONGLONG when, WCHAR* out, DWORD room) { static int (*f)(ULONGLONG, WCHAR*, DWORD); if (!f) f = (int (*)(ULONGLONG, WCHAR*, DWORD))xamCall(487); return f(when, out, room); }
static int newProfile(DWORD user) { static int (*f)(DWORD, DWORD); if (!f) f = (int (*)(DWORD, DWORD))xamCall(719); return f(user, 0); }
static int openProfile(ULONGLONG who, const char* root, DWORD, void* about) { static int (*f)(ULONGLONG, const char*, DWORD, void*); if (!f) f = (int (*)(ULONGLONG, const char*, DWORD, void*))xamCall(567); return f(who, root, 0, about); }
// The answers to some messages have grown (the selected row of a list: 8 bytes in 6770, 28 now) and would run over what lies behind them on the old program's stack. Every message goes out with room to spare and comes back in its old size
static int roomyMessage(int (*send)(void*, DWORD*), void* o, DWORD* m)
{
    const DWORD n = m[3]; BYTE* own = (BYTE*)m[4]; if (!own || !n || n > 96) return send(o, m); DWORD big[40]; wipe(big, 40); for (DWORD i = 0; i < n; i++) ((BYTE*)big)[i] = own[i];
    m[4] = (DWORD)big; const int r = send(o, m); m[4] = (DWORD)own; for (DWORD i = 0; i < n; i++) own[i] = ((BYTE*)big)[i]; return r;
}
static int sendRoomy(void* o, DWORD* m) { static int (*f)(void*, DWORD*); if (!f) f = (int (*)(void*, DWORD*))xamCall(863); return roomyMessage(f, o, m); }
static int spreadRoomy(void* o, DWORD* m) { static int (*f)(void*, DWORD*); if (!f) f = (int (*)(void*, DWORD*))xamCall(887); return roomyMessage(f, o, m); }
// The voice chat of the system (FD): two of its questions look different since 6770
static int askChat(DWORD m, void* p, void* q) { static int (*f)(DWORD, DWORD, void*, void*); if (!f) f = (int (*)(DWORD, DWORD, void*, void*))xamCall(500); return f(0xFD, m, p, q); }
static int chats(DWORD* out)                                                             // the open chats: four of 48 bytes were asked for, five come now, and there is a second answer that may be left out
{
    static DWORD all[72]; wipe(all, 72); DWORD p[2] = { (DWORD)all, 0 }; const int r = askChat(0x10000C, p, NULL); for (int i = 0; i < 48; i++) out[i] = all[i]; for (int i = 0; i < 4; i++) if (out[i * 12] > 2) out[i * 12] = 0; return r;
}
static int toChat(DWORD user, ULONGLONG who, DWORD flag)                                 // speak in this chat; user 255: in none
{
    ULONGLONG p[5] = { 0 }; DWORD* w = (DWORD*)p; static XOVERLAPPED over; wipe((DWORD*)&over, sizeof over / 4); w[0] = user; w[2] = user == 255 ? 0 : 1; p[2] = who; w[8] = flag; return askChat(0x100004, p, &over);
}
static int setupTexture(UINT w, UINT h, DWORD format, void* bits, IDirect3DTexture9* t, UINT* pitch)   // as 6770 did it: a picture over memory that is already there
{
    XGSetTextureHeader(w, h, 1, 0, (D3DFORMAT)format, 0, 0, 0, 0, t, NULL, NULL); XGOffsetResourceAddress(t, bits); if (pitch) { XGTEXTURE_DESC d; XGGetTextureDesc(t, 0, &d); *pitch = d.RowPitch; } return 0;
}
static int noPreview(void*, void*, void*, void*, DWORD* a, DWORD* b, DWORD* c, DWORD* d) { *a = *b = *c = *d = 1; return 0; }   // the picture of the camera is not drawn; its page wants four things that are not zero to open at all
static int endPreview(DWORD* a, DWORD* b, DWORD* c, DWORD* d) { *a = *b = *c = *d = 0; return 0; }
static const struct { const char* who; DWORD at; void* to; } changed[] = { { "hud", 0x913F698C, (void*)sendRoomy }, { "hud", 0x913F68DC, (void*)spreadRoomy }, { "signin", 0x9010C144, (void*)sendRoomy }, { "friends", 0x9012EEBC, (void*)sendRoomy }, { "friends", 0x9012F46C, (void*)spreadRoomy }, { "gamerprofile", 0x9011D0CC, (void*)sendRoomy }, { "vk", 0x917DE9E0, (void*)sendRoomy }, { "createprofile", 0x9010B254, (void*)sendRoomy }, { "deviceselector", 0x916D4A84, (void*)sendRoomy }, { "feedback", 0x9010DE94, (void*)sendRoomy }, { "voicemail", 0x90128E18, (void*)sendRoomy }, { "quickchat", 0x901141CC, (void*)sendRoomy }, { "minimediaplayer", 0x90110E0C, (void*)sendRoomy }, { "hud", 0x913F6F8C, (void*)timeText }, { "hud", 0x913F6F9C, (void*)dateText }, { "hud", 0x913F70BC, (void*)openProfile }, { "signin", 0x9010C4D4, (void*)dateText }, { "signin", 0x9010C474, (void*)newProfile }, { "friends", 0x9012F62C, (void*)timeText }, { "friends", 0x9012F61C, (void*)dateText }, { "gamerprofile", 0x9011D62C, (void*)dateText }, { "voicemail", 0x90129188, (void*)setupTexture } };
static bool isWord(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void gone(const char* n)                                                         // what 6770 called in xam and what xam no longer has: a call there lands nowhere
{
    for (int i = 0; i < sizeof changed / sizeof changed[0]; i++) if (isWord(changed[i].who, n)) jump(changed[i].at, changed[i].to);
    if (n[0] == 'h') { jump(0x913F52A0, messenger); jump(0x913F689C, failed); jump(0x913F6D9C, noMessenger); jump(0x913F732C, showsMessenger); jump(0x913F716C, failed); jump(0x913F706C, background); }      // the last one: number 450, see background(); in the newer system it is XamTaskGetStatus, which takes the user's number for an address and brings the console down. Then: picture of the banner, Messenger, friends from Messenger, fault of a device
    if (n[0] == 'g') jump(0x9011C418, messenger); if (n[0] == 'v' && n[1] == 'k') jump(0x917DE6D8, messenger);
    if (n[0] == 'q') { jump(0x90112EE8, chats); jump(0x90112F28, toChat); jump(0x90112FD8, messenger); jump(0x9011471C, none); jump(0x9011482C, savesMessenger); jump(0x901147DC, none); jump(0x9011479C, failed); }
    if (n[0] == 'f' && n[1] == 'r') { jump(0x9012DAF0, messenger); jump(0x9012F0BC, dashContext); jump(0x9012F20C, noMessenger); jump(0x9012F57C, showMessenger); jump(0x9012F50C, showsMessenger); jump(0x9012F56C, savesMessenger); }
    
#ifdef TRACE
    if (n[0] == 'f' && n[1] == 'r') { HANDLE x = NULL; XexGetModuleHandle("xam.xex", &x); XexGetProcedureAddress(x, 855, (void**)&realScene); XexGetProcedureAddress(x, 857, (void**)&realFirst); jump(0x9012F03C, sceneSaid); jump(0x9012F44C, firstSaid); }
#endif
    if (n[0] == 'v' && n[1] == 'o') { jump(0x901291B8, noPreview); jump(0x901291C8, endPreview); jump(0x901291D8, none); }               // the picture of the camera
}
static LONG bringApp(const char* name, DWORD kind, DWORD version, HANDLE* out)            // where xam loads a program of its own: the old one, if we have it
{
    if (App* a = appNamed(name))
    {
        char path[240]; int n = 0; for (const char* c = HERE; *c; c++) path[n++] = *c; for (const char* c = a->old; *c; c++) path[n++] = *c; for (const char* c = ".xex"; *c; c++) path[n++] = *c; path[n] = 0; DWORD* self = (DWORD*)((BYTE*)out - 8); const LONG r = XexLoadImage(path, 0x40000008, 0, out); a->last = r;
        if (r >= 0 && self[3]) { for (int i = 0; i < APPS; i++) if (app[i].h == *out) app[i].h = NULL; a->h = *out; a->loads++; gone(a->old); modern(*out); a->proc = (Proc)self[3]; self[3] = (DWORD)hears[a - app]; return r; } if (r >= 0) { XexUnloadImage(*out); *out = NULL; }
    }
    return XexLoadImage(name, kind, version, out);
}
static int (*sizeOnDisk)(const char*, void*); static int notOnDisk(const char* name, void* out) { return appNamed(name) ? -1 : sizeOnDisk(name, out); }   // some of the newer ones lie on the hard drive and would be fetched from there
static void call(DWORD at, DWORD to) { *(volatile DWORD*)at = 0x48000001 | (to - at & 0x3fffffc); __dcbst(0, (void*)at); __sync(); __emit(0x4c00012c); }
static LONG folder;
static void letters()                                                                   // the font of 6770 under the name of the one the Guide uses; the system's own version of the file has other letters. Without it, or when it is refused, the console's own stays
{
    if (folder < 0 || !present("font.xtt")) return; const WCHAR* name = *(const WCHAR**)0x81A827D0; int (*add)(const void*, int) = (int (*)(const void*, int))0x817DEA18; const WCHAR* signs = NULL; { static WCHAR own[260]; const WCHAR* more = ((const WCHAR* (*)(DWORD))xamCall(1421))(0); if (((int (*)(DWORD, DWORD, WCHAR*))xamCall(1420))(0, 260, own) < 0) own[0] = 0; const void* e[5] = { L"BladesSigns", own, more, NULL, NULL }; if (own[0] && add(e, 0) >= 0) signs = L"BladesSigns"; }   // the console's own font is asked for what the old one lacks, like the G of the gamerscore
    const void* d[5] = { name, L"file://blades:/font.xtt", NULL, NULL, signs }; const int r = add(d, 1); DbgPrint("GUIDE letters %08X\n", r); if (r < 0) ((int (*)(int))0x816C8450)(0);
}
static int paint()                                                                       // called by xam itself, in the place of its own "load the look of the Guide again"
{
    WCHAR s[160]; int n = add(s, 0, L"memory://"); n = hex(s, n, (DWORD)skinPack); s[n++] = ','; n = hex(s, n, skinBytes); n = add(s, n, L"#skin.xur"); s[n] = 0; letters(); freeVisuals(NULL); result[0] = loadVisual(s, NULL);
    if (FAILED(result[0])) { freeVisuals(NULL); result[1] = XexLoadImage("\\SystemRoot\\huduiskin.xex", 0x40000008, 0, &skin); if (result[1] >= 0) { place(skin, L"skin", L"skin.xur", s, 160); result[2] = loadVisual(s, NULL); } } if (SUCCEEDED(result[0])) { jump(0x816C8A48, place); jump(0x816C8B00, placeToo); jump(0x81692CC0, hints);  result[3] = ((HRESULT (*)(void*))0x816929B8)(*(void**)0x81AA2160); } done = 1; return 0;
}
static int enroll(const DWORD* c, void** out)                                            // XuiRegisterClass: the description of a class has got one field more since 6770 ("details", before the three functions), without this every old page is refused and stays a picture with nothing behind it
{
    DWORD now[10]; const bool old = c && (!c[6] || c[7] && c[7] < 0x10000); if (old) { now[0] = c[0]; now[1] = c[1]; now[2] = c[2]; now[3] = 0; for (int i = 3; i < 8; i++) now[i + 1] = c[i]; now[9] = 0; c = now;
#ifdef TRACE
        static Handler table[96]; if (!table[0]) Fill<95>::in(table); int i = 0; while (i < tracedOnes && (traced[i].to != (Handler)now[4] || traced[i].name != (const WCHAR*)c[1])) i++; if (i < 96) { if (i == tracedOnes) tracedOnes++; traced[i].to = (Handler)now[4]; traced[i].name = (const WCHAR*)c[1]; now[4] = (DWORD)table[i]; }
#endif
    }
    const int r = ((int (*)(const DWORD*, void*, void**))0x817B87D8)(c, NULL, out); if (old) { seen.test[0]++; if (r < 0) { DbgPrint("GUIDE class %S refused %08X\n", (const WCHAR*)c[1], r); seen.test[1]++; seen.test[2] = r; note((const WCHAR*)c[1]); } } return r;
}
#ifdef TRACE
static int popup(BYTE* a, DWORD* e) { static int said; const int k = ((int (*)(BYTE*, DWORD*))0x816AA470)(a, e); if (said++ < 12) DbgPrint("GUIDE pop-up %d -> %08X, last page %S\n", e[2], k, (const WCHAR*)seen.name[(seen.names - 1) % 12]); return k; }
#endif
static DWORD WINAPI work(void*)
{
    HANDLE xam = NULL; XexGetModuleHandle("xam.xex", &xam); XexGetProcedureAddress(xam, 2058, (void**)&loadVisual); XexGetProcedureAddress(xam, 2056, (void**)&freeVisuals); XexGetProcedureAddress(xam, 795, (void**)&locator); XexGetProcedureAddress(xam, 562, (void**)&nextProfile); XexGetProcedureAddress(xam, 863, (void**)&tellXui); XexGetProcedureAddress(xam, 810, (void**)&child); XexGetProcedureAddress(xam, 831, (void**)&outer); XexGetProcedureAddress(xam, 748, (void**)&uiActive);
    if (*(DWORD*)0x816C8500 != 0x7d8802a6 || *(DWORD*)0x816C8518 != 0x7c651b78 || (DWORD)loadVisual != 0x817c62c0) { DbgPrint("GUIDE another system version\n"); return 0; }
    { HANDLE me = NULL; if (XexGetModuleHandle("guide.xex", &me) || !me) return 0; const WORD l = *(WORD*)((BYTE*)me + 0x24) / 2; const WCHAR* w = *(const WCHAR**)((BYTE*)me + 0x28); int n = 0, cut = 0; for (; n < l && n < 160 && w[n]; n++) { HERE[n] = (char)w[n]; if (w[n] == '\\') cut = n + 1; } const char* sub = "media\\guide\\"; for (n = cut; *sub; n++) HERE[n] = *sub++; HERE[n] = 0; }   // the kernel's entry for a module: its full name
    skinBytes = bring("skin.xzp", skinPack, sizeof skinPack); hudBytes = bring("hud.xzp", hudPack, sizeof hudPack); xamBytes = bring("xam.xzp", xamPack, sizeof xamPack); cardBytes = bring("card.xzp", cardPack, sizeof cardPack); sharedBytes = bring("shared.xzp", sharedPack, sizeof sharedPack);
    if (!skinBytes || !hudBytes || !xamBytes || !cardBytes || !sharedBytes || !present("hud.xex")) { DbgPrint("GUIDE files missing in %s: %d %d %d %d %d\n", HERE, skinBytes, hudBytes, xamBytes, cardBytes, sharedBytes); return 0; }
    for (int quiet = 0, i = 0; quiet < 20; i++) { nap(100); quiet = uiActive() ? 0 : quiet + 1; if (i > 6000) return 0; }   // two seconds without the Guide or a message on screen
    XexGetModuleHandle("hud.xex", &hud); DbgPrint("GUIDE start, hud %p\n", hud);
    Name l = { 21, 22, "\\System??\\blades:" }, d = { 0, sizeof HERE, HERE }; while (HERE[d.length]) d.length++; d.length--; l.length = 0; while (l.text[l.length]) l.length++; l.room = l.length + 1; folder = ObCreateSymbolicLink(&l, &d); DWORD was0[4]; for (int i = 0; i < 4; i++) was0[i] = ((DWORD*)0x816C8500)[i]; jump(0x816C8500, paint); ((int (*)())0x816CAB08)(); for (int i = 0; !done && i < 100; i++) nap(100); DbgPrint("GUIDE look %s: 6770 %08X, own %08X %08X, frame %08X\n", done ? "done" : "never asked for", result[0], result[1], result[2], result[3]); nap(500);
    if (!done || FAILED(result[0])) { for (int i = 0; i < 4; i++) ((volatile DWORD*)0x816C8500)[i] = was0[i]; __dcbst(0, (void*)0x816C8500); __sync(); __emit(0x4c00012c); DbgPrint("GUIDE stays as it was\n"); return 0; }   // the old look was refused: the console's own is back, nothing else is touched
    for (int i = 0; hud && i < 4; i++) { const LONG r = XexUnloadImage(hud); HANDLE h = NULL; XexGetModuleHandle("hud.xex", &h); DbgPrint("GUIDE unload %08X, now %p\n", r, h); hud = h; }
    if (*(DWORD*)0x816939D0 == 0x481297e1) { *(volatile DWORD*)0x816939D0 = 0x60000000; __dcbst(0, (void*)0x816939D0); __sync(); __emit(0x4c00012c); }   /* a question box: xam puts B behind A in one row, the old look has a place of its own for it */ if (*(DWORD*)0x817B8A58 == 0x7c852378 && *(DWORD*)0x817B8A5C == 0x38800000 && (*(DWORD*)0x817B8A64 == 0 || *(DWORD*)0x817B8A64 == 0x60000000)) jump(0x817B8A58, enroll); else DbgPrint("GUIDE classes not translated %08X\n", *(DWORD*)0x817B8A64); char old[220]; { int n = 0; for (const char* c = HERE; *c; c++) old[n++] = *c; for (const char* c = "hud.xex"; *c; c++) old[n++] = *c; old[n] = 0; } volatile DWORD* proc = (volatile DWORD*)0x81AA0B58; const DWORD was = *proc; *proc = 0; HANDLE h = NULL; const LONG r = XexLoadImage(old, 8, 0, &h); if (r >= 0 && !*proc) *proc = 0x913E4000; if (r >= 0) *proc = (DWORD)hear; DbgPrint("GUIDE seen at %p\n", &seen); DbgPrint("GUIDE entry was %08X, is %08X\n", was, *proc); DbgPrint("GUIDE 6770 hud %08X at %p\n", r, h); if (r < 0) { const LONG b = XexLoadImage("hud.xex", 0x40000008, 0, &h); DbgPrint("GUIDE own hud back %08X\n", b); }
    else { DWORD* id = (DWORD*)RtlImageXexHeaderField(*(void**)((BYTE*)h + 0x58), 0x40006); DbgPrint("GUIDE version %08X\n", id ? id[1] : 0); if (id) id[1] = id[2] = 0x20449700; }   // xam asks for its own version when it opens the Guide
    if (r >= 0 && h) { gone("hud"); if (*(DWORD*)0x913EA690 == 0x7d8802a6) jump(0x913EA690, search); hud = h; jump(0x816C8A48, place); jump(0x816C8B00, placeToo); } if (r >= 0)
    {
         sizeOnDisk = (int (*)(const char*, void*))0x817F5818;
        if (*(DWORD*)0x816BCDC8 == 0x483b54ed && *(DWORD*)0x816BCD70 == 0x48138aa9) { jump(0x816C8A58, bringApp); jump(0x816C8A68, notOnDisk); call(0x816BCDC8, 0x816C8A58); call(0x816BCD70, 0x816C8A68);
#ifdef TRACE
            if (*(DWORD*)0x816AB510 == 0x4bffef61) { jump(0x816C8A78, popup); call(0x816AB510, 0x816C8A78); }
#endif
            DbgPrint("GUIDE programs ready, folder %08X, at %p\n", folder, app); }
    }
    if (h) *(HANDLE*)0x81AA0B5C = h; DbgPrint("GUIDE done\n");
    return 0;
}
BOOL WINAPI DllMain(HANDLE, DWORD reason, void*) { if (reason == DLL_PROCESS_ATTACH) { HANDLE t; DWORD id; if (ExCreateThread(&t, 0x10000, &id, NULL, work, NULL, 2 | 1 << 28) >= 0) NtClose(t); } return TRUE; }
