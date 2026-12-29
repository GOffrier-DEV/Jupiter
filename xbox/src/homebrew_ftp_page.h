// The page of the FTP server: on and off, where it is reached, user name and password, the last transfers. The server itself is homebrew_ftp.h.
// Off until the user starts it, and never without a password: the first one is made up here and kept in Jupiter's folder.
#pragma once
namespace homebrew { namespace ftp
{
static bool g_on; static char g_shown[16]; static volatile LONG g_edits;
#if defined TEST_HB || defined TEST_PAD
static const char* const kSettings = "game:\\testdata\\homebrew.ini";
#else
static const char* const kSettings = "game:\\homebrew.ini";
#endif
static bool goodWord(const char* s, int least) { const int n = (int)strlen(s); if (n < least || n > 23) return false; for (; *s; s++) if (*s <= ' ' || *s > '~') return false; return true; }
static bool saveSettings() { char t[128]; sprintf_s(t, "user=%s\r\npassword=%s\r\n", g_user, g_password); return writeSmall(kSettings, t, (DWORD)strlen(t)); }
static bool newPassword()
{
    static const char k[] = "abcdefghjkmnpqrstuvwxyz23456789"; BYTE b[10]; KRNL_PROC(394, void, (BYTE*, DWORD), XeCryptRandom); if (!XeCryptRandom) return false;
    XeCryptRandom(b, sizeof b); for (int i = 0; i < 10; i++) g_password[i] = k[b[i] % (sizeof k - 1)]; g_password[10] = 0; return saveSettings();
}
static bool loadSettings()                                                               // false: there is no password that would last
{
    if (goodWord(g_password, 4)) return true; char t[512]; DWORD n = 0;
    if (readSmall(kSettings, t, sizeof t - 1, n)) { t[n] = 0; char* next = NULL; for (char* l = strtok_s(t, "\r\n", &next); l; l = strtok_s(NULL, "\r\n", &next)) { if (!strncmp(l, "user=", 5) && goodWord(l + 5, 1)) strcpy_s(g_user, l + 5); if (!strncmp(l, "password=", 9) && goodWord(l + 9, 4)) strcpy_s(g_password, l + 9); } }
    return goodWord(g_password, 4) || newPassword();
}
static const char* start()                                                               // NULL = running
{
    if (g_on) return NULL; if (!loadSettings()) { g_password[0] = 0; return "The password could not be saved, so the server stays off"; } shell::progress("Starting the FTP server", -1); const char* e = FtpStart(g_shown); shell::progressEnd(); sys::logf("ftp: %s, port %d\n", e ? e : "running", g_port);
    if (!e) { g_on = true; return NULL; } FtpStop();
    return !strcmp(e, "NO NETWORK") ? "The console has no network connection" : !strcmp(e, "NETWORK ERROR") ? "The network could not be started" : !strcmp(e, "PORT 21 IN USE") ? "Every port for the server is taken" : "The server could not be started";
}
static void stop() { if (!g_on) return; FtpStop(); g_on = false; sys::logf("ftp: stopped\n"); }
static void follow() { if (g_on && FtpMoved(g_ip)) { stop(); start(); } }                 // the console has another address now
static DWORD stamp() { return !g_on ? g_edits : (g_edits + g_xferN + FtpGone()) * 8 + FtpClients() + 1; }
static void addressText(char* o, int cap) { _snprintf_s(o, cap, _TRUNCATE, g_port == 21 ? "ftp://%s" : "ftp://%s:%d", g_ip, g_port); }

static void fill(shell::Page& p)
{
    strcpy_s(p.a, "Select"); char t[64]; if (g_on) addressText(t, sizeof t); shell::Row* r = p.add("Server", g_on ? "On, %s" : "Off", t); r->flags = shell::TOGGLE | (g_on ? shell::ON : 0); r->id = 1; const bool ready = loadSettings();
    if (g_on) { addressText(t, sizeof t); p.add("Address", "%s", t); if (g_port != 21) p.add("Port", "%d, another program holds port 21", g_port); const int n = FtpClients(); p.add("Connected", n ? "%d" : "Nobody", n); }
    p.add("User name", "%s", g_user)->id = 2; p.add("Password", "%s", ready ? g_password : "Cannot be saved")->id = 3; p.add("New password", "Makes one up")->id = 4;
    FtpXfer x[FTP_RECENT]; const int n = g_on ? FtpRecent(x) : 0; if (n) p.add("Last files")->flags = shell::HEADER;
    for (int i = 0; i < n; i++) { char s[24], f[64]; sizeText(s, sizeof s, x[i].bytes); shown(f, sizeof f, x[i].name); p.add(f, "%s, %s%s", x[i].store ? "Received" : "Sent", s, x[i].live ? " so far" : x[i].done ? "" : ", not finished"); }
}
static shell::Result act(const shell::Page& p, int row, WORD button)
{
    if (row < 0 || button != XINPUT_GAMEPAD_A) return shell::STAY; const DWORD id = p.rows[row].id; char t[64];
    if (id == 1) { if (g_on) stop(); else if (const char* e = start()) shell::toast("%s", e); return shell::REFRESH; }
    if (id == 2 || id == 3)
    {
        if (!shell::keyboard(anyPad(), id == 2 ? "FTP user name" : "FTP password", id == 2 ? g_user : g_password, t, sizeof t)) return shell::STAY;
        if (!goodWord(t, id == 2 ? 1 : 4)) { shell::toast(id == 2 ? "1 to 23 letters and digits, no spaces" : "4 to 23 letters and digits, no spaces"); return shell::STAY; }
        strcpy_s(id == 2 ? g_user : g_password, 24, t); shell::toast(saveSettings() ? "Saved" : "It could not be saved and counts for now only"); return shell::REFRESH;
    }
    if (id == 4 && shell::ask("Make a new password? Programs on your PC that know the old one need the new one.", "New password")) { shell::toast(newPassword() ? "The password has changed" : "It could not be saved and counts for now only"); return shell::REFRESH; } return shell::STAY;
}
} }
