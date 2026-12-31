// The System tab: temperatures, fan, storage, network, Jupiter's settings, the console's settings, information and the way out.
// Test flags: TEST_DUMP=4 prints every page; TEST_SYSTEM=1 checks settings.ini in testdata, measures the first device and, once, restarts Jupiter; TEST_SETTINGS=<fourteen digits> forces the settings (settings.h).
#pragma once
#include "xmp.h"
#pragma comment(lib, "xmp.lib")
#include "settings.h"
#include "system_console.h"
#include "system_storage.h"
#include "system_network.h"
#include "system_power.h"
#include "system_change.h"
#include "system_family.h"
#include "system_lan.h"
namespace tab_system
{
using namespace shell;
enum { ROOT, HEAT, FAN, STORAGE, NETWORK, OWN, CONSOLE, INFO, LEAVE, DEVICE, TEST, DISCORD };
enum { OFF = 100, RESTART, AGAIN, STOCK, TO_SETTINGS, TO_FAMILY, TO_NETWORK, MANAGE, MAC, DEFAULTS, D_LINK, D_UNLINK, D_CANCEL, D_ON, D_MUSIC, D_FILMS, D_GAMES, D_COVERS, OPTION = 200 };
static bool showMac, wantTest; static DWORD spaceSeen;

static const char* freeText()
{
    if (!spaceSeen || GetTickCount() - spaceSeen > 15000) { storage::list(); spaceSeen = GetTickCount() | 1; }
    static char s[40]; s[0] = 0; const XDEVICE_DATA* d = NULL; for (int i = 0; i < storage::devices && !d; i++) if (storage::device[i].DeviceType == XCONTENTDEVICETYPE_HDD) d = &storage::device[i]; if (!d && storage::devices) d = storage::device;
    if (d) sprintf_s(s, "%s free", storage::bytes(d->ulDeviceFreeBytes)); return s;
}
static Row* open(Page& p, const char* name, DWORD kind, const char* detail) { Row* r = p.add(name, "%s", detail); r->flags = PAGE; r->id = kind; return r; }

static void fillRoot(Page& p)
{
    strcpy_s(p.title, "System"); strcpy_s(p.a, "Open"); char s[64] = "";
    if (console::heatKnown) sprintf_s(s, "CPU %d\xB0, GPU %d\xB0", console::degrees(console::heat[console::CPU]), console::degrees(console::heat[console::GPU])); open(p, "Temperatures", HEAT, s);
    open(p, "Fan speed", FAN, "Set by the console"); open(p, "Storage", STORAGE, freeText());
    net::Status n; const DWORD l = net::link(); open(p, "Network", NETWORK, !(l & XNET_ETHERNET_LINK_ACTIVE) ? "Not connected" : net::status(n) && n.address ? net::dotted(n.address) : net::linkText(l));
    open(p, "Discord", DISCORD, !settings::now.discord ? "Off" : presence::shared && presence::shared->status == PRESENCE_ONLINE ? "Connected" : "On"); open(p, "Dashboard settings", OWN, "Sound, horror, shake"); open(p, "Console settings", CONSOLE, "Display, clock, family");
    if (settings::now.skin > 0) { p.add("Family settings", "Opens the stock dashboard")->id = TO_FAMILY; open(p, "Xbox LIVE Vision", change::VISION, "Camera"); }   // the Blades look has them on the first page
    const console::Version* k = console::kernel(); s[0] = 0; if (k) sprintf_s(s, "Kernel %u", k->build); open(p, "System information", INFO, s); open(p, "Turn off", LEAVE, "Turn off or restart");
}
static void fillHeat(Page& p)
{
    strcpy_s(p.title, "Temperatures"); if (!console::heatKnown) { p.state = FAILED; strcpy_s(p.note, "The sensors do not answer"); return; } strcpy_s(p.x, settings::now.fahrenheit ? "Celsius" : "Fahrenheit");
    for (int i = 0; i < console::SENSORS; i++) p.add(console::kSensor[i], "%d \xB0%c, highest %d \xB0%c", console::degrees(console::heat[i]), console::unit(), console::degrees(console::top[i]), console::unit());
}
static void fillFan(Page& p)
{
    strcpy_s(p.title, "Fan speed"); p.add("Control", "Set by the console"); p.add("Speed", "The console does not report it"); p.add("Manual control", "Not available")->flags = DIM;
}
static void fillStorage(Page& p)
{
    strcpy_s(p.title, "Storage"); strcpy_s(p.a, "Open"); storage::list(); spaceSeen = GetTickCount() | 1; if (!storage::devices) { p.state = FAILED; strcpy_s(p.note, "No storage device found"); return; }
    for (int i = 0; i < storage::devices; i++)
    {
        const XDEVICE_DATA& d = storage::device[i]; char n[64]; sys::narrow(n, sizeof n, d.wszFriendlyName); if (!n[0]) strcpy_s(n, d.DeviceType == XCONTENTDEVICETYPE_HDD ? "Hard drive" : "Memory unit");
        Row* r = p.add(n, d.ulDeviceBytes ? "%s free of %s" : "", storage::bytes(d.ulDeviceFreeBytes), storage::bytes(d.ulDeviceBytes)); r->flags = PAGE; r->id = DEVICE; r->data = d.DeviceID;
    }
    p.add("Manage storage", "Opens the system's own screen")->id = MANAGE;
}
static void fillDevice(Page& p)
{
    const DWORD id = (DWORD)p.data; storage::measure(id); const XDEVICE_DATA* d = storage::find(id); const storage::Usage* u = storage::usage(id);
    if (!d) { p.state = FAILED; strcpy_s(p.note, "The device was removed"); return; } const ULONGLONG used = d->ulDeviceBytes - d->ulDeviceFreeBytes;
    p.add("Free", "%s", storage::bytes(d->ulDeviceFreeBytes)); p.add("Used", "%s of %s", storage::bytes(used), storage::bytes(d->ulDeviceBytes)); if (!u) return;
    if (u->state == storage::BROKEN) { p.add("Contents", "Cannot be read")->flags = DIM; return; } const bool done = u->state == storage::DONE; if (done) strcpy_s(p.x, "Measure again");
    char s[40]; sprintf_s(s, "%d files", u->files); p.add(done ? "What uses it" : "Measuring", "%s", s)->flags = HEADER; ULONGLONG sum = 0;
    for (int i = 0; i < storage::KINDS; i++) { sum += u->kind[i]; if (u->kind[i]) p.add(storage::kKind[i], "%s", storage::bytes(u->kind[i])); }
    if (u->folders || u->folder[storage::FOLDERS - 1]) p.add("Other folders")->flags = HEADER;
    int by[storage::FOLDERS], n = 0; for (int i = 0; i < u->folders && i < storage::FOLDERS - 1; i++) { int k = n++; for (; k && u->folder[by[k - 1]] < u->folder[i]; k--) by[k] = by[k - 1]; by[k] = i; } by[n++] = storage::FOLDERS - 1;      // largest first, loose files last
    for (int j = 0; j < n; j++) { const int i = by[j]; const bool rest = i == storage::FOLDERS - 1; sum += u->folder[i]; if (u->folder[i]) p.add(rest ? "Loose files" : u->name[i], "%s", storage::bytes(u->folder[i])); }
    if (done) { if (used > sum) p.add("Reserved and not counted", "%s", storage::bytes(used - sum)); if (u->unread) p.add("Folders that could not be read", "%d", u->unread); }
}
static void fillNetwork(Page& p)
{
    strcpy_s(p.title, "Network"); const DWORD l = net::link(); const bool on = (l & XNET_ETHERNET_LINK_ACTIVE) != 0; p.add("Connection", "%s%s", net::linkText(l), !on || l & XNET_ETHERNET_LINK_WIRELESS ? "" : l & XNET_ETHERNET_LINK_FULL_DUPLEX ? ", full duplex" : l & XNET_ETHERNET_LINK_HALF_DUPLEX ? ", half duplex" : "");
    net::Status s; const bool known = net::status(s); XNADDR a; ZeroMemory(&a, sizeof a); const DWORD how = net::XNetGetTitleXnAddr ? net::XNetGetTitleXnAddr(1, &a) : 0;
    if (on && known && s.address) p.add("IP address", "%s%s", net::dotted(s.address), how & XNET_GET_XNADDR_DHCP ? ", automatic" : how & XNET_GET_XNADDR_STATIC ? ", manual" : ""); else p.add("IP address", on ? "None" : "");
    if (on && known) { if (s.mask) p.add("Subnet mask", "%s", net::dotted(s.mask)); if (s.gateway[0]) p.add("Gateway", "%s", net::dotted(s.gateway[0])); for (int i = 0; i < 4; i++) if (s.dns[i]) p.add(i ? "Other DNS server" : "DNS server", "%s", net::dotted(s.dns[i])); }
    p.add("Xbox LIVE", "%s", net::liveText(net::live()));
    BYTE mac[6]; Row* r = p.add("MAC address", "Press A to show"); r->id = MAC; if (showMac) { if (console::config(2, 1, mac, 6)) sprintf_s(r->detail, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]); else strcpy_s(r->detail, "Cannot be read"); }
    open(p, "Test connection", TEST, "Network, address, LIVE"); open(p, "Edit settings", lan::EDIT, "Address, DNS, PPPoE"); p.add("Wireless networks", "Opens the stock dashboard")->id = TO_NETWORK; strcpy_s(p.a, "Select");
}
static void fillTest(Page& p)
{
    strcpy_s(p.title, "Connection test"); strcpy_s(p.x, "Test again"); if (wantTest) { wantTest = false; net::test(); }
    for (int i = 0; i < net::steps; i++) p.add(net::step[i].name, "%s", net::step[i].result); if (net::passed) p.add("Result", "Everything works");
}

// ---- Jupiter's own settings
static const char *const kOff[] = { "Off", "On" }, *const kStrength[] = { "Off", "Low", "Normal" }, *const kUnit[] = { "Celsius", "Fahrenheit" }, *const kTab[] = { "Games", "Homebrew", "Media", "Profile", "System" };
#define BLADES_BIN "game:\\media\\blades.bin"
#define BLADES_FONT "game:\\media\\blades_font.bin"
static const char* const kSkin[] = { "Jupiter", "Blades, silver", "Blades, dark", "Blades, blue" };
static const struct { const char* name; int settings::Values::*at; int count; const char* const* text; } kOption[] = {
    { "Sound volume", &settings::Values::volume, 11, NULL }, { "Music volume", &settings::Values::loud, 21, NULL }, { "Quieter under music", &settings::Values::duck, 2, kOff }, { "Horror events", &settings::Values::horror, 2, kOff }, { "Camera shake", &settings::Values::shake, 3, kStrength },
    { "Dust and lens streaks", &settings::Values::dust, 3, kStrength }, { "Motion blur in jumps", &settings::Values::blur, 2, kOff }, { "Temperatures in", &settings::Values::fahrenheit, 2, kUnit }, { "Start on", &settings::Values::tab, 5, kTab }, { "Timing bar", &settings::Values::timing, 2, kOff }, { "Look", &settings::Values::skin, 4, kSkin } };
static bool skins() { static int is = -1; if (is < 0) is = GetFileAttributesA(BLADES_BIN) != settings::kNoFile && GetFileAttributesA(BLADES_FONT) != settings::kNoFile; return is > 0; }   // its files come from the user's own copy of the old system, see tools\\blades.mjs
enum { OPTIONS = sizeof kOption / sizeof *kOption };
static void fillOwn(Page& p)
{
    strcpy_s(p.title, "Dashboard settings"); strcpy_s(p.a, "Change"); strcpy_s(p.x, "Back a step");
    for (int i = 0; i < OPTIONS; i++) { if (kOption[i].text == kSkin && !skins()) continue; const int v = settings::now.*kOption[i].at; Row* r = kOption[i].text ? p.add(kOption[i].name, "%s", kOption[i].text[v]) : p.add(kOption[i].name, !v ? "Off" : kOption[i].count == 21 ? "%d%%" : "%d of 10", kOption[i].count == 21 ? v * 5 : v); r->id = OPTION + i; if (kOption[i].text == kOff) r->flags = (WORD)(TOGGLE | (v ? ON : 0)); }
    p.add("Restore defaults")->id = DEFAULTS;
}
static void fillDiscord(Page& p)
{
    strcpy_s(p.title, "Discord"); strcpy_s(p.a, "Select"); const settings::Values& v = settings::now; const PresenceShared* s = presence::shared;
    Row* r = p.add("Show what I do", v.discord ? "On" : "Off"); r->id = D_ON; r->flags = (WORD)(TOGGLE | (v.discord ? ON : 0)); if (!v.discord) { p.add("Your Discord profile shows the game, film or song", "")->flags = DIM; return; }
    if (!s) { p.add("Not available", "%s", presence::problem)->flags = DIM; return; } char t[128]; WCHAR w[128]; const long now = s->status;
#define UTF(from) (MultiByteToWideChar(CP_UTF8, 0, from, -1, w, 128) ? (sys::narrow(t, sizeof t, w), t) : "")
    if (now == PRESENCE_CODE) { p.add("1. Open on a phone or PC", "discord.com/activate"); p.add("2. Enter this code", "%.4s %s", s->code, strlen(s->code) > 4 ? s->code + 4 : ""); p.add("Cancel", "Waiting for you")->id = D_CANCEL; return; }
    if (now == PRESENCE_ASKING) { p.add("Link account", "Asking Discord for a code"); return; }
    if (now == PRESENCE_UNLINKED || now == PRESENCE_OFF && !s->account[0]) { p.add("Link account", "%s", s->problem[0] ? s->problem : "With a code, no password")->id = D_LINK; return; }
    p.add("Account", "%s", UTF(s->account)); p.add("Connection", "%s", now == PRESENCE_ONLINE ? "Connected" : now == PRESENCE_WAITING ? s->problem : "Connecting"); if (now == PRESENCE_ONLINE) p.add("Shown now", "%s", s->shown[0] ? UTF(s->shown) : "Nothing");
#undef UTF
    static const struct { const char* name; int settings::Values::*at; DWORD id; } kShow[] = { { "Games", &settings::Values::discordGames, D_GAMES }, { "Films", &settings::Values::discordFilms, D_FILMS }, { "Music", &settings::Values::discordMusic, D_MUSIC } };
    p.add("What to show")->flags = HEADER; for (int i = 0; i < 3; i++) { r = p.add(kShow[i].name, v.*kShow[i].at ? "On" : "Off"); r->id = kShow[i].id; r->flags = (WORD)(TOGGLE | (v.*kShow[i].at ? ON : 0)); }
    if (v.discordMusic) { r = p.add("Album covers, looked up online", v.discordCovers ? "On" : "Off"); r->id = D_COVERS; r->flags = (WORD)(TOGGLE | (v.discordCovers ? ON : 0)); }
    p.add("Unlink account")->id = D_UNLINK;
}
static void store() { if (!settings::save()) toast("The settings could not be saved"); }

// ---- the console's settings, in the order of the old dashboard; system_change.h has their pages
static void fillConsole(Page& p)
{
    strcpy_s(p.title, "Console settings"); XVIDEO_MODE v; XGetVideoMode(&v); char s[64]; using namespace change;
    sprintf_s(s, "%u x %u%s, %s", v.dwDisplayWidth, v.dwDisplayHeight, v.fIsInterlaced ? " interlaced" : "", v.fIsWideScreen ? "Widescreen" : "Normal"); link(p, "Display", DISPLAY, s); link(p, "Audio", SOUND, value(DIGITAL)); if (settings::now.skin > 0) link(p, "Themes", OWN, "The look of Jupiter");
    link(p, "Language", TONGUE, value(TONGUE)); clockText(s); link(p, "Clock", CLOCK, s); link(p, "Locale", PLACE, value(PLACE)); link(p, "Startup", STARTUP, value(STARTUP)); sprintf_s(s, "Auto-Off %s", now(POWER) ? "on" : "off"); link(p, "Shutdown", SHUTDOWN, s);
    link(p, "Screen Saver", DIM_, value(DIM_)); link(p, "Remote Control", REMOTE, value(REMOTE)); if (settings::now.skin > 0) link(p, "System Info", INFO, ""); else { p.add("Family Settings", "Opens the stock dashboard")->id = TO_FAMILY; link(p, "Xbox LIVE Vision", VISION, ""); }
}
static void fillInfo(Page& p)
{
    strcpy_s(p.title, "System information"); const char* t = console::type(); if (t) p.add("Console", "%s", t); const console::Version* k = console::kernel(); if (k) p.add("Kernel", "%u.%u.%u.%u", k->major, k->minor, k->build, k->fix);
    if (console::XamGetSystemVersion) { const DWORD v = console::XamGetSystemVersion(); p.add("Dashboard", "%u.%u.%u.%u", v >> 28, v >> 24 & 15, v >> 8 & 0xffff, v & 255); }
    MEMORYSTATUS m; m.dwLength = sizeof m; GlobalMemoryStatus(&m); p.add("Memory", "%u MB free of %u MB", m.dwAvailPhys >> 20, m.dwTotalPhys >> 20);
    const DWORD up = GetTickCount() / 60000; if (up >= 1440) p.add("Running for", "%u d %u h %u min", up / 1440, up / 60 % 24, up % 60); else p.add("Running for", "%u h %u min", up / 60, up % 60);
    p.add("Jupiter", "Version " JUPITER_VERSION ", " __DATE__);
}
static void fillLeave(Page& p)
{
    strcpy_s(p.title, "Turn off"); strcpy_s(p.a, "Select"); p.add("Turn off", "The console switches off")->id = OFF; p.add("Restart", "The whole console")->id = RESTART;
    p.add("Restart Jupiter", "Only this program")->id = AGAIN; p.add("Stock dashboard", "Leave Jupiter")->id = STOCK;
}
static void fill(Page& p)
{
    if (change::fill(p) || family::fill(p) || lan::fill(p)) return;
    switch (p.kind)
    {
    case ROOT: fillRoot(p); break; case HEAT: fillHeat(p); break; case FAN: fillFan(p); break; case STORAGE: fillStorage(p); break; case NETWORK: fillNetwork(p); break; case OWN: fillOwn(p); break;
    case CONSOLE: fillConsole(p); break; case INFO: fillInfo(p); break; case LEAVE: fillLeave(p); break; case DEVICE: fillDevice(p); break; case TEST: fillTest(p); break; case DISCORD: fillDiscord(p); break; default: p.state = FAILED; strcpy_s(p.note, "Not available");
    }
}
static void opening(const Page& p, int row, char* arg) { wantTest = true; change::open(p, row, arg); lan::wantLoad = true; }                         // the test runs when its page opens, not every time it is drawn again

static Result leave(bool gone) { if (!gone) toast("That did not work"); return gone ? AWAY : STAY; }
static Result toStock(DWORD command) { return ask("This opens the stock dashboard. Jupiter closes.", "Open", "Cancel") ? leave(power::stock(command)) : STAY; }
static Result act(const Page& p, int row, WORD button)
{
    Result r; if (change::act(p, row, button, r) || family::act(p, row, button, r) || lan::act(p, row, button, r)) return r; if (row < 0) return STAY; const DWORD id = p.rows[row].id; const bool a = button == XINPUT_GAMEPAD_A, x = button == XINPUT_GAMEPAD_X;
    if (p.kind == HEAT && x) { settings::now.fahrenheit ^= 1; store(); return REFRESH; }
    if (p.kind == DEVICE && x) { storage::measure((DWORD)p.data, true); return REFRESH; }
    if (p.kind == TEST && x) { wantTest = true; return REFRESH; }
    if (p.kind == OWN && id >= OPTION && id < OPTION + OPTIONS && (a || x)) { int& v = settings::now.*kOption[id - OPTION].at; const int n = kOption[id - OPTION].count; v = (v + (a ? 1 : n - 1)) % n; store(); return REFRESH; }
    if (!a) return STAY;
    switch (id)
    {
    case D_ON: settings::now.discord ^= 1; store(); presence::apply(); return REFRESH; case D_COVERS: settings::now.discordCovers ^= 1; store(); presence::apply(); return REFRESH; case D_MUSIC: settings::now.discordMusic ^= 1; store(); presence::apply(); return REFRESH; case D_FILMS: settings::now.discordFilms ^= 1; store(); presence::apply(); return REFRESH; case D_GAMES: settings::now.discordGames ^= 1; store(); presence::apply(); return REFRESH;
    case D_LINK: case D_CANCEL: if (presence::shared) presence::shared->order = id == D_LINK ? PRESENCE_LINK : PRESENCE_CANCEL; return REFRESH;
    case D_UNLINK: if (presence::shared && ask("Unlink your Discord account from this console?", "Unlink")) presence::shared->order = PRESENCE_UNLINK; return REFRESH;
    case DEFAULTS: if (ask("Set every dashboard setting back to its default?", "Restore")) { settings::now = settings::kDefault; store(); presence::apply(); return REFRESH; } return STAY;
    case MAC: showMac = !showMac; return REFRESH;
    case MANAGE:
    {
        static XCONTENTDEVICEID chosen; DWORD user = 0; while (user < XUSER_MAX_COUNT && XUserGetSigninState(user) == eXUserSigninState_NotSignedIn) user++; if (user == XUSER_MAX_COUNT) { toast("Sign in first"); return STAY; }
        ULARGE_INTEGER none; none.QuadPart = 0; XOVERLAPPED o; ZeroMemory(&o, sizeof o); const DWORD e = XShowDeviceSelectorUI(user, XCONTENTTYPE_SAVEDGAME, XCONTENTFLAG_MANAGESTORAGE | XCONTENTFLAG_FORCE_SHOW_UI, none, &chosen, &o);
        if (e != ERROR_IO_PENDING) { toast("The storage screen did not open"); return STAY; } wait(o, INFINITE); return REFRESH;
    }
    case TO_SETTINGS: return toStock(power::SETTINGS); case TO_FAMILY: return toStock(power::FAMILY); case TO_NETWORK: return toStock(power::NETWORK);
    case OFF: return ask("Turn off the console?", "Turn off", "Cancel", true) ? leave(power::off()) : STAY;
    case RESTART: return ask("Restart the console?", "Restart", "Cancel", true) ? leave(power::restart()) : STAY;
    case AGAIN: return ask("Restart Jupiter?", "Restart", "Cancel", true) ? leave(power::again()) : STAY;
    case STOCK: return ask("Go to the stock dashboard?", "Go", "Cancel", true) ? leave(power::stock(power::MAIN_MENU)) : STAY;
    } return STAY;
}
#ifdef TEST_SYSTEM
static void restartTest();
#endif
static DWORD stamp()                                                                     // changes when something shown here has changed
{
#ifdef TEST_SYSTEM
    restartTest();
#endif
    console::readHeat(); XMP_STATE m = XMP_STATE_IDLE; settings::music = XMPGetStatus(&m) == ERROR_SUCCESS && m == XMP_STATE_PLAYING; storage::resume();
    DWORD h = 2166136261u; for (int i = 0; i < console::SENSORS; i++) h = (h ^ (console::heatKnown ? console::degrees(console::heat[i]) : 0)) * 16777619u; SYSTEMTIME t; GetLocalTime(&t);
    h = (h ^ net::link()) * 16777619u; h = (h ^ (DWORD)net::live()) * 16777619u; h = (h ^ t.wMinute) * 16777619u; h = (h ^ storage::serial) * 16777619u; if (presence::shared) h = (h ^ presence::shared->change) * 16777619u; if (storage::running) h ^= GetTickCount() / 2000; return h;
}

#ifdef TEST_SYSTEM
static void check(const char* what, bool ok) { sys::logf("CHECK %s: %s\n", ok ? "ok" : "FAILED", what); }
static void put(const char* path, const char* text) { HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); DWORD n; if (h != INVALID_HANDLE_VALUE) { WriteFile(h, text, (DWORD)strlen(text), &n, NULL); CloseHandle(h); } }
static bool second;
static void show(DWORD kind, ULONGLONG data)
{
    Page& p = *newPage(); p.kind = kind; p.data = data; p.state = READY; fill(p); sys::logf("SHOW %s: state %d %s\n", p.title, p.state, p.note); for (int i = 0; i < p.count; i++) sys::logf("  %s | %s | %x\n", p.rows[i].name, p.rows[i].detail, p.rows[i].flags); delete[] p.rows; delete &p;
}
static void selfTest()
{
    struct Mark { char tag[8]; } mark; DWORD size = 0; second = XGetLaunchDataSize(&size) == ERROR_SUCCESS && size >= sizeof mark && XGetLaunchData(&mark, sizeof mark) == ERROR_SUCCESS && !strcmp(mark.tag, "JUPTEST");
    if (second) { sys::logf("CHECK ok: Jupiter restarted itself\nTEST done\n"); return; }
    using settings::now; using settings::kDefault; using settings::save; const char *ini = SETTINGS_DIR "settings.ini", *tmp = SETTINGS_DIR "settings.tmp"; CreateDirectoryA("game:\\testdata", NULL); DeleteFileA(ini); DeleteFileA(tmp);
    settings::load(); check("no file gives defaults", !memcmp(&now, &kDefault, sizeof now)); now.volume = 3; now.shake = 1; now.tab = 4; check("save", save()); check("no .tmp left", GetFileAttributesA(tmp) == settings::kNoFile);
    now = kDefault; settings::load(); check("saved values come back", now.volume == 3 && now.shake == 1 && now.tab == 4); now.volume = 4; check("save over an old file", save()); now = kDefault; settings::load(); check("second save comes back", now.volume == 4);
    put(ini, "volume=99\r\nshake=x\r\nhorror=0\r\n\x01\x02=\r\n"); settings::load(); check("damaged lines are skipped, good ones kept", now.volume == 10 && now.shake == 2 && now.horror == 0);
    put(ini, "volume=5\r\n"); put(tmp, "volume=7\r\nend=1\r\n"); settings::load(); check("a whole .tmp beats half an .ini", now.volume == 7); DeleteFileA(ini); DeleteFileA(tmp); settings::load();
    for (int i = 0; i < storage::devices; i++) sys::logf("device %d type %u\n", i, storage::device[i].DeviceType);
    storage::list(); if (storage::devices) { storage::measure(storage::device[0].DeviceID); for (int i = 0; i < 300 && storage::usage(storage::device[0].DeviceID)->state < storage::DONE; i++) Sleep(500); }
    char me[160] = ""; check("own file found", power::self(me, sizeof me)); sys::logf("own file %s\n", me);
    for (int i = 0; i < storage::devices; i++) if (storage::usage(storage::device[i].DeviceID)) show(DEVICE, storage::device[i].DeviceID); wantTest = true; show(TEST, 0);
}
static void restartTest() { char me[160]; static struct { char tag[8]; } mark = { "JUPTEST" }; static bool once; if (once || second || !power::self(me, sizeof me)) return; once = true; XSetLaunchData(&mark, sizeof mark); sys::logf("restarting\n"); power::again(); }
#endif
static void load()
{
    console::readHeat();
#ifdef TEST_CHANGE
    change::test(); lan::test();
#endif
#ifdef TEST_SYSTEM
    selfTest();
#endif
}
static const Tab tab = { load, fill, act, opening, stamp };
}
