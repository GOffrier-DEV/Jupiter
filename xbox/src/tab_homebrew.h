// The Homebrew tab: File manager, Homebrews and Emulators, Plugins, FTP server, Title updates, Launch an XEX.
#pragma once
#include "package_sign.h"
#include "games_launch.h"                                                               // starting things and reading programs is the Games tab's code; each file is taken once, whoever includes it first
#include "games_files.h"
#include "homebrew_files.h"
#include "homebrew_xex.h"
#include "homebrew_plugins.h"
#include "homebrew_updates.h"
#include "homebrew_browser.h"
#include "homebrew_ftp.h"
#include "homebrew_ftp_page.h"
#include "homebrew_apps.h"
#include "plugins.h"
#include "market.h"
namespace homebrew
{
static void stop() { ftp::stop(); }                                                      // call before anything is launched or the console is turned off
static shell::Result start(const char* path)
{
    if (!exists(path)) { shell::toast("The file is no longer there"); return shell::REFRESH; } if (within(path, "game:\\jupiter.xex")) { shell::toast("Jupiter is already running"); return shell::STAY; }
    Xex x; if (!readXex(path, x)) { shell::toast("This is not a program the console can start"); return shell::STAY; } if (x.isDll()) { shell::toast("This is a plugin, not a program"); return shell::STAY; } stop(); return games::startXex(path);
}
static shell::Result startPackage(const void* content, const char* name) { return games::startPackage(content, "default.xex", name); }
}
#ifdef TEST_HB
#include "homebrew_test.h"
#endif
namespace tab_homebrew
{
using namespace homebrew;
enum { APPS = 1, PLUGINS, FTP, UPDATES, PLUGIN };
static void load()
{
    mount(); loadPlugins();
#ifdef TEST_HB
    homebrew_test::run();
#endif
}
static void fill(shell::Page& p)
{
    if (fillPicker(p) || market::fill(p)) return; char t[48];
    switch (p.kind)
    {
    case MANAGE: fillFolder(p); return;
    case MANAGE_ITEM: fillItem(p); return;
    case APPS: fillApps(p); return;
    case PLUGINS: plugins::fillList(p, PLUGIN); return;
    case PLUGIN: plugins::fillOne(p); return;
    case FTP: ftp::fill(p); return;
    case UPDATES: fillUpdates(p); return;
    }
    strcpy_s(p.title, "Homebrew"); strcpy_s(p.a, "Open"); ULONGLONG f, n; if (space("Hdd:\\", f, n)) { sizeText(t, sizeof t - 8, f); strcat_s(t, " free"); } else strcpy_s(t, "Drives and folders");
    shell::Row* r = p.add("File manager", "%s", t); r->id = MANAGE; r = p.add("Homebrews and Emulators", appsKnown ? "%d found" : "Programs on your drives", appCount); r->id = APPS;
    loadPlugins(); const int own = plugins::count(false); r = p.add("Plugins", own ? "%d installed, %d on" : "None", own, plugins::count(true)); r->id = PLUGINS;
    if (ftp::g_on) ftp::addressText(t, sizeof t); else strcpy_s(t, "Off"); r = p.add("FTP server", "%s", t); r->id = FTP; r = p.add("Title updates"); r->id = UPDATES; if (updatesKnown) sprintf_s(r->detail, updateCount ? "%d installed" : "None", updateCount);
    r = p.add("Launch an XEX", "Browse"); r->id = PICK_FILE; r->data = filter(".xex"); for (int i = 0; i < p.count; i++) p.rows[i].flags = shell::PAGE; if (settings::now.skin > 0) market::roots(p);   // the Marketplace blade
}
static void open(const shell::Page& p, int row, char* arg) { if (openPicker(p, row, arg)) return; if (p.kind == MANAGE) rowPath(p, row, arg); }
static shell::Result act(const shell::Page& p, int row, WORD button)
{
    char path[PATH]; if (picked(p, row, button, path)) return start(path); shell::Result r; if (market::act(p, row, button, r)) return r;
    switch (p.kind)
    {
    case MANAGE: return actFolder(p, row, button);
    case MANAGE_ITEM: return actItem(p, row, button);
    case APPS: return actApps(p, row, button);
    case PLUGIN: return plugins::actOne(p, row, button);
    case FTP: return ftp::act(p, row, button);
    case UPDATES: return actUpdates(p, row, button);
    }
    return shell::STAY;
}
static DWORD stamp()                                                                    // files changed, somebody connected, or a drive came or went
{
#ifdef TEST_NO_STAMP
    return 0;
#endif
    ftp::follow(); DWORD d = 0; for (int i = 0; i < DRIVES; i++) { char r[32]; ULONGLONG f, t; sprintf_s(r, "%s\\", kDrives[i].link); if (space(r, f, t)) d |= 1u << i; } return ((DWORD)(changes * 64 + ftp::stamp()) << 8 | d) + (DWORD)market::version * 0x01000193;
}
static const shell::Tab tab = { load, fill, act, open, stamp };
}
