// Test builds only (TEST_HB): everything here creates, changes and deletes files under game:\testdata and nowhere else. Prints PASS or FAIL lines, then HB done.
#pragma once
namespace homebrew_test
{
using namespace homebrew;
static int bad, good; static volatile LONG reply, stopAt; static char asked[256];
static void check(bool ok, const char* what) { ok ? good++ : bad++; sys::logf("%s %s%s%s\n", ok ? "PASS" : "FAIL", what, ok ? "" : " | toast: ", ok ? "" : shell::toastLine.text); }
static DWORD WINAPI hand(void*) { for (;; Sleep(2)) { if (shell::dialog.open && !shell::dialog.answer) { strcpy_s(asked, shell::dialog.text); sys::logf("ASK %s [%s/%s%s]\n", shell::dialog.text, shell::dialog.yes, shell::dialog.no, shell::dialog.hold ? ", hold" : ""); shell::dialog.answer = reply; while (shell::dialog.open && shell::dialog.answer) Sleep(1); } if (stopAt && shell::work.on && shell::work.part > .3f) { stopAt = 0; shell::work.cancel = 1; } } }
static bool make(const char* path, DWORD n, BYTE seed) { BYTE* b = (BYTE*)malloc(n + 1); for (DWORD i = 0; i < n; i++) b[i] = (BYTE)(i * 7 + (i >> 9) + seed); const bool ok = writeSmall(path, (char*)b, n); free(b); return ok; }
static bool equal(const char* a, const char* b) { const ULONGLONG n = fileSize(a); if (n == ~0ull || n != fileSize(b)) return false; char *x = (char*)malloc((size_t)n + 1), *y = (char*)malloc((size_t)n + 1); DWORD i, j; const bool ok = readSmall(a, x, (DWORD)n, i) && readSmall(b, y, (DWORD)n, j) && !memcmp(x, y, (size_t)n); free(x); free(y); return ok; }
static void wipe(const char* path) { if (!within(path, "game:\\testdata") || !exists(path)) return; char a[PATH]; strcpy_s(a, path); Job j; j.verb = "Wiping"; deleteTree(a, j); shell::progressEnd(); }
static int entries(const char* f) { Listing l; return list(f, l) ? l.n : -1; }
static bool leftovers(const char* f) { Listing l; list(f, l); for (int i = 0; i < l.n; i++) if (l.v[i].name[0] == '~' || strstr(l.v[i].name, "jupiter-new") || strstr(l.v[i].name, "jupiter-old")) return true; return false; }

static void dump(const char* title, DWORD kind, const char* arg, ULONGLONG data, int most = 14)
{
    static shell::Page *p, like; if (!p) p = shell::newPage(); ZeroMemory(&like, sizeof like); like.tab = 1; like.depth = 1; like.kind = kind; like.data = data; strcpy_s(like.arg, arg); strcpy_s(like.title, title); const DWORD t = GetTickCount(); shell::fillPage(*p, like);
    sys::logf("PAGE %s | %d rows, state %d, %s (%u ms) A=%s X=%s Y=%s\n", p->title, p->count, p->state, p->note, GetTickCount() - t, p->a, p->x, p->y); for (int i = 0; i < min(p->count, most); i++) sys::logf("   %s | %s | flags %x image %d\n", p->rows[i].name, p->rows[i].detail, p->rows[i].flags, p->rows[i].image);
}

static void iniTests()
{
    char real[PATH]; static char b[MAX_INI + 1]; DWORD n = 0; const int found = findIni(real); check(found == 1 && readSmall(real, b, MAX_INI, n), "read the console's launch.ini"); if (!found) return;
    static Plugins p; check(parsePlugins(b, n, p) && p.count > 0, "parse launch.ini"); for (int i = 0; i < p.count; i++) { char l[200]; const DWORD z = min(p.v[i].end - p.v[i].line, 199ul); memcpy(l, b + p.v[i].line, z); l[z] = 0; sys::logf("  slot %d %s '%s' line '%s'\n", p.v[i].slot, p.v[i].on ? "on" : "off", p.v[i].file, l); }
    static const struct { const char* text; int count; const char* what; } kOdd[] = { { "[Plugins]\nplugin1 = Hdd:\\a.xex", 1, "LF only, no newline at the end" }, { "[plugins]\r\n  PLUGIN2=Usb:\\b.XEX  \r\n;plugin3 = Hdd:\\c.xex\r\n; plugin4 = Hdd:\\d.xex\r\nplugin5 =\r\n[Settings]\r\nplugin1 = Hdd:\\no.xex\r\n", 2, "spaces, case, comments, other sections" },
        { "[Settings]\r\nx = 1\r\n", -1, "no plugin section" }, { "[Plugins]\r\nplugin1 = a.xex\r\n[Plugins]\r\n", -1, "two plugin sections" }, { "\xEF\xBB\xBF[Plugins]\r\n", -1, "byte order mark" }, { "", -1, "empty file" }, { "[Plugins]\r\nplugin6 = Hdd:\\a.xex\r\nplugin1 = \r\nplugin12 = Hdd:\\a.xex\r\n", 0, "numbers that do not exist" } };
    for (int i = 0; i < sizeof kOdd / sizeof *kOdd; i++) { const bool ok = parsePlugins(kOdd[i].text, (DWORD)strlen(kOdd[i].text), p); check(kOdd[i].count < 0 ? !ok : ok && p.count == kOdd[i].count, kOdd[i].what); }
    { char z[] = "[Plugins]\r\nplugin1 = Hdd:\\a.xex\r\n"; z[20] = 0; check(!parsePlugins(z, sizeof z - 1, p), "a zero byte is refused"); }
}
static void fileTests()
{
#define T "Hdd:\\DEVKIT\\Homebrew\\Jupiter\\testdata\\"
    wipe(T "a"); wipe(T "b"); CreateDirectoryA(T "a", NULL); CreateDirectoryA(T "b", NULL); CreateDirectoryA(T "a\\tree", NULL); CreateDirectoryA(T "a\\tree\\deep", NULL); CreateDirectoryA(T "a\\tree\\empty", NULL);
    check(make(T "a\\tree\\zero", 0, 0) && make(T "a\\tree\\one.bin", 1, 1) && make(T "a\\tree\\deep\\chunk.bin", CHUNK, 2) && make(T "a\\tree\\deep\\more.bin", CHUNK * 3 + 17, 3) && make(T "a\\big.bin", 24 << 20, 4) && make(T "a\\x.bin", 1000, 5), "make files");
    Paths p; ZeroMemory(&p, sizeof p); p.add(T "a\\tree"); p.add(T "a\\big.bin"); reply = 2; DWORD t = GetTickCount(); put(T "b", p, false); sys::logf("  copied 25.5 MB in %u ms: %s\n", GetTickCount() - t, shell::toastLine.text);
    check(equal(T "a\\big.bin", T "b\\big.bin") && equal(T "a\\tree\\deep\\more.bin", T "b\\tree\\deep\\more.bin") && equal(T "a\\tree\\deep\\chunk.bin", T "b\\tree\\deep\\chunk.bin") && equal(T "a\\tree\\one.bin", T "b\\tree\\one.bin") && equal(T "a\\tree\\zero", T "b\\tree\\zero") && isFolder(T "b\\tree\\empty"), "copy a folder and a file");
    { WIN32_FILE_ATTRIBUTE_DATA x, y; GetFileAttributesExA(T "a\\big.bin", GetFileExInfoStandard, &x); GetFileAttributesExA(T "b\\big.bin", GetFileExInfoStandard, &y); check(!CompareFileTime(&x.ftLastWriteTime, &y.ftLastWriteTime), "the date is kept"); }
    p.n = 0; p.add(T "a\\x.bin"); make(T "b\\x.bin", 500, 9); reply = 2; put(T "b", p, false); check(fileSize(T "b\\x.bin") == 500, "same name, skip"); reply = 1; put(T "b", p, false); check(equal(T "a\\x.bin", T "b\\x.bin") && !leftovers(T "b"), "same name, replace");
    put(T "a", p, false); check(equal(T "a\\x.bin", T "a\\x (2).bin"), "copy into its own folder"); p.n = 0; p.add(T "a\\tree"); asked[0] = 0; put(T "a\\tree\\deep", p, false); check(!exists(T "a\\tree\\deep\\tree"), "a folder into itself is refused");
    wipe(T "b\\big.bin"); p.n = 0; p.add(T "a\\big.bin"); stopAt = 1; put(T "b", p, false); check(!exists(T "b\\big.bin") && !leftovers(T "b") && !shell::work.on, "stopping cleans up"); sys::logf("  %s\n", shell::toastLine.text); stopAt = 0;
    make(T "b\\big.bin", 777, 1); reply = 1; stopAt = 1; put(T "b", p, false); check(fileSize(T "b\\big.bin") == 777 && !leftovers(T "b"), "stopping a replacement keeps the old file"); stopAt = 0; wipe(T "b\\big.bin");
    testRoom = 1000; put(T "b", p, false); check(!exists(T "b\\big.bin"), "too little space is refused"); sys::logf("  %s\n", shell::toastLine.text); testRoom = 0;
    put(T "b", p, true); check(!exists(T "a\\big.bin") && fileSize(T "b\\big.bin") == 24 << 20, "move a file"); p.n = 0; p.add(T "a\\tree"); reply = 1; put(T "b", p, true); check(!exists(T "a\\tree") && isFolder(T "b\\tree\\empty"), "move a folder onto one with the same name"); sys::logf("  %s\n", shell::toastLine.text);
    { char deep[PATH] = T "b"; while (strlen(deep) < 200) { strcat_s(deep, "\\123456789012345678901234567890"); CreateDirectoryA(deep, NULL); } p.n = 0; p.add(T "b\\tree"); put(deep, p, false); check(entries(deep) == 0, "a path over the limit is refused"); sys::logf("  %s\n", shell::toastLine.text); }
    { char q[PATH], n[PATH]; stored(n, sizeof n, "caf\xE9.bin"); join(q, T "a", n); make(q, 10, 1); dump("letters", MANAGE, T "a", 0, 9); char w[PATH]; strcpy_s(w, T "a\\caf\xE9.bin"); repair(w); check(!strcmp(w, q) && exists(w), "a name with an accent is found again"); }
    { const Volume v = volume(T); check(v.fatx && v.maxName == 42, "drive limits"); check(badName("1234567890123456789012345678901234567890123", v) && !badName("123456789012345678901234567890123456789012", v) && badName("a:b", v) && badName("a+b", v) && badName("", v) && badName("a.", v) && !badName("Game [v1.2] (EU).xex", v), "names"); }
    char why[128]; check(guard("Hdd:\\", why, 128) == REFUSE && guard("Hdd:", why, 128) == REFUSE && guard("Dvd:\\x", why, 128) == REFUSE, "a whole drive is refused"); check(guard("game:\\", why, 128) == REFUSE || guard("Hdd:\\DEVKIT\\Homebrew\\Jupiter", why, 128) == WARN, "Jupiter's folder"); check(guard("Hdd:\\DEVKIT\\Homebrew", why, 128) == WARN, "a folder above Jupiter"); check(guard("Hdd:\\Content", why, 128) == WARN && guard("Hdd:\\content\\0000000000000000", why, 128) == WARN && guard("Hdd:\\launch.ini", why, 128) == WARN, "system folders"); check(guard("Hdd:\\Music", why, 128) == FREE, "an ordinary folder");
    { Paths r; ZeroMemory(&r, sizeof r); r.add("Hdd:\\"); reply = 2; check(!removeAll(r), "deleting a drive is refused"); r.n = 0; r.add(homebrew::plugins.count ? homebrew::plugins.v[0].file : "Hdd:\\launch.ini"); asked[0] = 0; check(!removeAll(r) && asked[0], "deleting a start-up file warns first"); free(r.v); }
    CreateDirectoryA(T "many", NULL); for (int i = entries(T "many"); i < 500; i++) { char f[PATH]; sprintf_s(f, T "many\\file %03d.txt", i); make(f, i, 0); } dump("many", MANAGE, "game:\\testdata\\many", 0, 3); check(entries(T "many") == 500, "500 files"); dump("More", MANAGE, "game:\\testdata\\many", (ULONGLONG)PER_PAGE << 32, 3);
    p.n = 0; p.add(T "many"); reply = 1; check(removeAll(p) && !exists(T "many"), "delete a folder with 500 files"); sys::logf("  %s\n", shell::toastLine.text);
    dump("a file", MANAGE_ITEM, "Hdd:\\DEVKIT\\Homebrew\\Jupiter\\testdata\\b\\big.bin", 0); clip.add(T "b\\big.bin"); dump("a folder", MANAGE_ITEM, "Hdd:\\DEVKIT\\Homebrew\\Jupiter\\testdata\\b", 0, 20); clip.n = 0; wipe(T "a"); wipe(T "b"); free(p.v);
}
static void w16(BYTE*& o, DWORD v) { *o++ = (BYTE)(v >> 8); *o++ = (BYTE)v; } static void w32(BYTE*& o, DWORD v) { w16(o, v >> 16); w16(o, v & 0xffff); }
static void xexTests()                                                                   // a hand-made program file with a title resource, as none on the console is unencrypted and has one
{
    static const BYTE kPng[72] = { 137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82, 0, 0, 0, 8, 0, 0, 0, 8, 8, 2, 0, 0, 0, 75, 109, 41, 220, 0, 0, 0, 15, 73, 68, 65, 84, 120, 156, 99, 56, 129, 3, 48, 12, 45, 9, 0, 156, 46, 150, 1, 161, 233, 50, 227, 0, 0, 0, 0, 73, 69, 78, 68, 174, 66, 96, 130 }; static BYTE b[8192]; ZeroMemory(b, sizeof b); BYTE* o = b; w32(o, 0x58455832); w32(o, 1); w32(o, 0x1000); w32(o, 0); w32(o, 0x200); w32(o, 4); w32(o, 0x2FF); w32(o, 0x100); w32(o, 0x3FF); w32(o, 0x140); w32(o, 0x10201); w32(o, 0x82000000); w32(o, 0x40006); w32(o, 0x180);
    o = b + 0x100; w32(o, 20); memcpy(o, "11223344", 8); o += 8; w32(o, 0x82002100); w32(o, 0x400); o = b + 0x140; w32(o, 24); w32(o, 1); w32(o, 0x100); w32(o, 0x1F00); w32(o, 0x800); w32(o, 0); o = b + 0x180; w32(o, 1); w32(o, 0x20000100); w32(o, 0); w32(o, 0x11223344);
    BYTE* r = b + 0x1000 + 0x100 + 0x100; o = r; memcpy(o, "XDBF", 4); o += 4; w32(o, 0x10000); w32(o, 2); w32(o, 2); w32(o, 0); w32(o, 0); w16(o, 2); w32(o, 0); w32(o, 0x8000); w32(o, 0); w32(o, sizeof kPng); w16(o, 3); w32(o, 0); w32(o, 1); w32(o, sizeof kPng); w32(o, 14 + 4 + 9); BYTE* z = o; memcpy(z, kPng, sizeof kPng); o = z + sizeof kPng; memcpy(o, "XSTR", 4); o += 4; w32(o, 1); w32(o, 13); w16(o, 1); w16(o, 0x8000); w16(o, 9); memcpy(o, "Test Cas\xC3", 9); memcpy(o + 7, "\xC3\xA9", 2);
    o = b + 0x204; w32(o, 0x3000); o = b + 0x310; w32(o, 0x82000000); writeSmall("game:\\testdata\\made.xex", (char*)b, sizeof b); Xex x; const bool ok = readXex("game:\\testdata\\made.xex", x); check(ok && x.titleId == 0x11223344, "read a program's header"); char name[48] = ""; short image = -1; titleOf("game:\\testdata\\made.xex", name, 48, image); check(!strcmp(name, "Test Ca\xE9") && image >= 0, "title and icon"); sys::logf("  '%s' image %d\n", name, image);
    // the same file as the SDK would encrypt it: the file's own key is encrypted with the development key (all zero), the image with the file's
    __declspec(align(16)) static BYTE state[512], own[16], sealed[16], zero[16], feed[16], plain[8192], crypt[8192]; for (int i = 0; i < 16; i++) own[i] = (BYTE)(i * 11 + 3); XeCryptAesKey(state, zero); XeCryptAesEcb(state, own, sealed, TRUE); XeCryptAesKey(state, own); memcpy(plain, b + 0x1000, 0x1000); XeCryptAesCbc(state, plain, 0x1000, crypt, feed, TRUE); memcpy(b + 0x1000, crypt, 0x1000); memcpy(b + 0x350, sealed, 16); o = b + 0x144; w32(o, 0x10001);
    writeSmall("game:\\testdata\\sealed.xex", (char*)b, sizeof b); name[0] = 0; image = -1; titleOf("game:\\testdata\\sealed.xex", name, 48, image); check(!strcmp(name, "Test Ca\xE9") && image >= 0, "title and icon of an encrypted program"); const int had = knownCount; image = -1; titleOf("game:\\testdata\\sealed.xex", name, 48, image); check(knownCount == had && image >= 0, "  kept: not read again");
    for (int i = 0; i < knownCount; i++) known[i].h.tried = 1; free(known[knownCount - 1].picture); known[knownCount - 1].picture = NULL; known[knownCount - 1].h.picture = 0; image = -1; titleOf("game:\\testdata\\sealed.xex", name, 48, image); check(knownCount == had && image >= 0 && known[had - 1].h.tried == READER, "  an old entry without a picture gets one new try"); knownNew = true; saveKnown(); const int kept = knownCount; for (int i = 0; i < knownCount; i++) free(known[i].picture); knownCount = 0; knownRead = false; loadKnown(); check(knownCount == kept && known[kept - 1].picture, "  written and read back"); wipe("game:\\testdata\\made.xex"); wipe("game:\\testdata\\sealed.xex");
}
static int total, signer[4], sign[4], packed, unclear, demos;
static void proof(const char* path, const char* what)                                    // a genuine package, and a copy of its head with one bit changed
{
    static BYTE b[0x10000]; package_sign::Report r; DWORD n = 0; HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); ReadFile(h, b, sizeof b, &n, NULL); CloseHandle(h); const char* c = "game:\\testdata\\changed.bin"; sys::logf("%s\n", what);
    writeSmall(c, (char*)b, n); package_sign::inspect(c, r); check(r.signer == package_sign::MICROSOFT, "  a true copy is Microsoft's"); b[0x230] ^= 1; writeSmall(c, (char*)b, n); package_sign::inspect(c, r); check(r.signer == package_sign::FORGED, "  one byte of the header changed: refused"); b[0x230] ^= 1; b[0x50] ^= 1; writeSmall(c, (char*)b, n); package_sign::inspect(c, r); check(r.signer == package_sign::FORGED, "  one byte of the signature changed: refused"); DeleteFileA(c);
}
static void signTests()
{
    const DWORD t0 = GetTickCount(); bool live = false, pirs = false; Listing u; list("Hdd:\\Content", u); for (int o = 0; o < u.n; o++)
    {
        char p[PATH]; sprintf_s(p, "Hdd:\\Content\\%s", u.v[o].name); Listing t; if (!u.v[o].folder || !list(p, t)) continue; for (int i = 0; i < t.n; i++)
        {
            char q[PATH]; if (!t.v[i].folder || !join(q, p, t.v[i].name)) continue; Listing k; if (!list(q, k)) continue; for (int j = 0; j < k.n; j++)
            {
                if (!k.v[j].folder || !_stricmp(k.v[j].name, "00010000") || !_stricmp(k.v[j].name, "00000001")) continue; char f[PATH]; join(f, q, k.v[j].name); Listing l; if (!list(f, l)) continue; for (int x = 0; x < l.n; x++)     // not profiles or saves
                {
                    char z[PATH]; if (l.v[x].folder || !_strnicmp(l.v[x].name, "PRISM_", 6) || !_strnicmp(l.v[x].name, "PRSM", 4) || !join(z, f, l.v[x].name)) continue; package_sign::Report r; if (!package_sign::inspect(z, r)) continue; total++; signer[r.signer]++;
                    if (r.signer == package_sign::MICROSOFT) { if (r.magic == 'LIVE' && !live) { live = true; proof(z, "LIVE"); } if (r.magic == 'PIRS' && !pirs) { pirs = true; proof(z, "PIRS"); } }
                    if (r.type != 0x80000 && r.type != 0xD0000) continue; demos++; for (int b = 0; b < 4; b++) sign[b] += r.signs >> b & 1; packed += homebrewPackage(z); unclear += r.unclear; sys::logf("  demo or arcade: title %08x signer %d signs %x program seen %d homebrew %d\n", r.title, r.signer, r.signs, r.programSeen, r.homebrew);
                }
            }
        }
    }
    sys::logf("SIGN %d packages in %u ms: Microsoft %d, console %d, forged %d, unknown %d. Demo or arcade %d: homebrew %d, unclear %d; signs header %d, title %d, program %d, media %d\n", total, GetTickCount() - t0, signer[1], signer[2], signer[3], signer[0], demos, packed, unclear, sign[0], sign[1], sign[2], sign[3]); check(live, "a genuine LIVE package was there to compare with"); sys::logf("  genuine PIRS seen: %d\n", pirs);
}
static void run()
{
    CreateDirectoryA("game:\\testdata", NULL); HANDLE h = CreateThread(NULL, 0, hand, NULL, 0, NULL); CloseHandle(h);
#ifdef TEST_PICTURES
    { static const char* const kReal[] = { "Hdd:\\DEVKIT\\Bean\\Bean.xex", "Hdd:\\Games\\DJ Hero 2\\default.xex", "Hdd:\\Games\\Call of Duty 4 - Modern Warfare\\default.xex" }; knownRead = true; for (int i = 0; i < 3; i++) { if (!exists(kReal[i])) continue; char n[48] = ""; short m = -1; titleOf(kReal[i], n, 48, m); check(n[0] && m >= 0, "name and picture out of a real encrypted program"); sys::logf("  %s -> '%s' image %d\n", kReal[i], n, m); } }
    wipe(kKnown); xexTests(); wipe(kKnown); knownCount = 0; knownRead = true; const DWORD t = GetTickCount(); findApps(); const DWORD first = GetTickCount() - t; int with = 0, packs = 0, enc = 0, res = 0, plainOnes = 0;
    for (int i = 0; i < appCount; i++)
    {
        const App& a = apps[i]; with += a.image >= 0; packs += a.package; if (a.package) { sys::logf("APP %s package image %d\n", a.name, a.image); continue; } char d[PATH + 64]; games::Facts f; games::Resource r; native(a.path, d, sizeof d); games::readProgram(d, f, &r); enc += r.encrypted; res += r.size != 0; plainOnes += a.image >= 0 && !r.encrypted;
        HANDLE h = CreateFileA(a.path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); DWORD k[6], v[2], q[5] = { 0 }; char names[80] = ""; if (readAt(h, 0, k, 24)) for (DWORD j = 0; j < k[5] && j < 128; j++) if (readAt(h, 24 + j * 8, v, 8) && v[0] == 0x2FF) { readAt(h, v[1], q, 4); for (DWORD m = 0; m < (q[0] - 4) / 16 && m < 6; m++) if (readAt(h, v[1] + 4 + m * 16, q + 1, 8)) { char one[9]; memcpy(one, q + 1, 8); one[8] = 0; strcat_s(names, one); strcat_s(names, " "); } } CloseHandle(h);
        sys::logf("APP %s title %08x title resource %u bytes, resources named [%s] image %d\n", a.name, f.title, r.size, names, a.image);
    }
    sys::logf("PICTURES %d programs, %d of them packages; without a picture before %d, now %d; title resource in %d; first look %u ms\n", appCount, packs, appCount - packs - plainOnes, appCount - with, res, first); appsKnown = false; const DWORD t2 = GetTickCount(); findApps(); sys::logf("  second look %u ms\n", GetTickCount() - t2);
#elif defined TEST_SIGN
    signTests(); dump("Apps", 1, "", 0, 12);
#elif defined TEST_FTP
    const char* e = ftp::start(); char a[64] = ""; if (!e) ftp::addressText(a, sizeof a); sys::logf("FTP %s %s user %s password %s\n", e ? e : "READY", a, ftp::g_user, ftp::g_password); dump("FTP server", 3, "", 0);
    if (!e) { const DWORD t = GetTickCount(); while (GetTickCount() - t < TEST_FTP * 1000 && !exists("game:\\testdata\\stop.txt")) Sleep(200); { char n[16] = "none"; DWORD k = 0; Sleep(500); if (readSmall("game:\\testdata\\stop.txt", n, 15, k)) n[k] = 0; sys::logf("the PC reports %s failures\n", n); check(!strcmp(n, "0"), "every check on the PC side"); } DeleteFileA("game:\\testdata\\stop.txt"); const DWORD s = GetTickCount(); ftp::stop(); sys::logf("FTP stopped in %u ms\n", GetTickCount() - s); e = ftp::start(); check(!e && ftp::g_port == 21, "starts again after stopping"); ftp::stop();
        XNetStartupParams x; ZeroMemory(&x, sizeof x); x.cfgSizeOfStruct = sizeof x; x.cfgFlags = XNET_STARTUP_BYPASS_SECURITY; WSADATA w; XNetStartup(&x); WSAStartup(MAKEWORD(2, 2), &w); SOCKET other = ftp::NetSocket(true); sockaddr_in at; ZeroMemory(&at, sizeof at); at.sin_family = AF_INET; at.sin_port = htons(21); const bool held = !bind(other, (sockaddr*)&at, sizeof at) && !listen(other, 1);
        e = ftp::start(); check(held && !e && ftp::g_port == 2121, "port 21 held by somebody else"); dump("FTP server on another port", 3, "", 0); ftp::stop(); closesocket(other); WSACleanup(); XNetCleanup(); }
#else
    iniTests(); fileTests(); xexTests(); dump("Homebrew", 0, "", 0); dump("File manager", MANAGE, "", 0); dump("Hard drive", MANAGE, "Hdd:\\", 0, 5); dump("Launch an XEX", PICK_FILE, "Hdd:\\", filter(".xex"), 60); dump("Pick a folder", PICK_FOLDER, "Hdd:\\", 0, 4); dump("Apps", 1, "", 0, 60); dump("Plugins", 2, "", 0); dump("FTP", 3, "", 0); dump("Updates", 4, "", 0, 40); dump("Updates again", 4, "", 0, 0);
    dump("Drive options", MANAGE_ITEM, "Hdd:\\", 0, 20); dump("Program", MANAGE_ITEM, "Hdd:\\DEVKIT\\Homebrew\\360DVD.xex", 0, 20); dump("Gone", MANAGE, "Usb0:\\x", 0); DWORD t = GetTickCount(); for (int i = 0; i < 20; i++) { ULONGLONG f, n; for (int k = 0; k < DRIVES; k++) { char r[32]; sprintf_s(r, "%s\\", kDrives[k].link); space(r, f, n); } } sys::logf("  a drive check takes %u ms / 20\n", GetTickCount() - t);
#endif
#ifdef TEST_LAST                                                                        // leaves nothing of these tests behind
    wipe("game:\\testdata\\ini"); wipe("game:\\testdata\\ftp"); wipe("game:\\testdata\\homebrew.ini"); wipe(kKnown); wipe("game:\\testdata\\speed.bin"); Sleep(3000); { Listing l; list("game:\\testdata", l); for (int i = 0; i < l.n; i++) sys::logf("  still in testdata: %s\n", l.v[i].name); } sys::logf("left in testdata: %d\n", entries("game:\\testdata"));
#endif
    sys::logf("HB done, %d passed, %d failed\n", good, bad);
}
#undef T
}
