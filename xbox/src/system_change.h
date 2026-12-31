// The console's own settings, changed here instead of in the stock dashboard. Where each one is kept, and what the stock dashboard writes, was read out of the dashboard of 6770 and holds for 17559.
// Every change is read back. Builds with TEST_PAD change a copy in memory only, so that every page can be tried; TEST_CHANGE=1 writes each setting back as it is and says whether that worked.
#pragma once
namespace change
{
using shell::Page; using shell::Row; using console::config;
KRNL_PROC(24, LONG, (WORD category, WORD setting, const void* from, WORD size), ExSetXConfigSetting);
KRNL_PROC(249, LONG, (const FILETIME* now, FILETIME* before), NtSetSystemTime);
KRNL_PROC(512, void, (DWORD config), XAudioSetSpeakerConfig);
KRNL_PROC(34, DWORD, (), HalGetCurrentAVPack);
XAM_PROC(971, DWORD, (), XGetAVPack);
XAM_PROC(418, void, (DWORD which), XamSetInactivityTimeFromConfig);                      // 0 screen saver, 1 auto-off: take the new time at once
XAM_PROC(458, void, (DWORD mute), XamMuteSound);
struct Timing { DWORD size, a, b; BYTE which, pad[3]; };                                // which: 0 the usual timing, 1 and up the others for the same mode
KRNL_PROC(468, DWORD, (DWORD w, DWORD h, float hz, DWORD scan, const Timing* timing), VdSetDisplayModeOverride);   // scan 1 interlaced, 2 progressive; all 0 = as the settings say. 0 = not possible
enum { USER = 3, CONSOLE_ = 7, BIAS = 1, STD_NAME, DLT_NAME, STD_DATE, DLT_DATE, STD_BIAS, DLT_BIAS, LANGUAGE = 9, VIDEO, AUDIO, FLAGS, COUNTRY = 14, FAMILY, LEVELS = 41, SAVER = 1, AUTO_OFF = 2 };
enum { NO_DST = 2, CLOCK24 = 8, START_DASH = 0x80, NO_EFFECTS = 0x100, START_TV = 0x800, AWAKE = 0x10000, START_MEDIA = 0x20000, WIDE = 0x10000 };

#if defined(TEST_PAD) || defined(TEST_DUMP)
static struct { WORD category, setting, size; BYTE is[64]; } copy_[60]; static int copies;
static bool get(WORD c, WORD s, void* to, WORD size) { for (int i = 0; i < copies; i++) if (copy_[i].category == c && copy_[i].setting == s) { memcpy(to, copy_[i].is, size); return true; } return config(c, s, to, size); }
static bool write(WORD c, WORD s, const void* from, WORD size) { int i = 0; while (i < copies && (copy_[i].category != c || copy_[i].setting != s)) i++; if (i == 60) return false; if (i == copies) copies++; copy_[i].category = c; copy_[i].setting = s; copy_[i].size = size; memcpy(copy_[i].is, from, size); return true; }
static const bool real = false;
#else
static bool get(WORD c, WORD s, void* to, WORD size) { return config(c, s, to, size); }
static bool write(WORD c, WORD s, const void* from, WORD size) { return ExSetXConfigSetting && ExSetXConfigSetting(c, s, from, size) >= 0; }
static const bool real = true;
#endif
static bool put(WORD c, WORD s, const void* from, WORD size)
{
    BYTE was[64] = { 0 }, is[64] = { 0 }; if (size > 64 || !get(c, s, was, size)) return false; if (!memcmp(was, from, size)) return true;
    const bool ok = write(c, s, from, size) && get(c, s, is, size) && !memcmp(is, from, size); DWORD a = 0, b = 0; memcpy((BYTE*)&a + 4 - min(size, 4), was, min(size, 4)); memcpy((BYTE*)&b + 4 - min(size, 4), from, min(size, 4)); if (c == USER && (s == 23 || s == 27 || s == 28)) { sys::logf("SETTING %u/%u: pass code or answer %s\n", c, s, ok ? "ok" : "REFUSED"); return ok; } sys::logf("SETTING %u/%u: %08X -> %08X %s\n", c, s, a, b, ok ? "ok" : "REFUSED"); return ok;
}
static DWORD number(WORD s) { DWORD v = 0; get(USER, s, &v, 4); return v; }
static bool flags(DWORD mask, DWORD bits) { DWORD v; if (!get(USER, FLAGS, &v, 4)) return false; v = v & ~mask | bits; return put(USER, FLAGS, &v, 4); }
static bool family() { BYTE b = 0; return get(USER, FAMILY, &b, 1) && b & 0x80; }

// ---- time zones: name, short names, minutes behind Greenwich, summer time, when winter and summer time begin (month, which week, weekday, hour)
static const struct Zone { const char *name, *std, *dlt; short bias, summer; BYTE winterAt[4], summerAt[4]; } kZone[] = {
    { "GMT-12 Tokelau", "IDLW", "", 720, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT-11 Samoa", "NT", "", 660, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT-10 Hawaii", "HST", "", 600, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { "GMT-09 Alaska", "YST", "YDT", 540, -60, { 11, 1, 0, 2 }, { 3, 2, 0, 2 } }, { "GMT-08 Pacific", "PST", "PDT", 480, -60, { 11, 1, 0, 2 }, { 3, 2, 0, 2 } }, { "GMT-07 Arizona", "AMST", "", 420, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { "GMT-07 Mountain", "MST", "MST", 420, -60, { 11, 1, 0, 2 }, { 3, 2, 0, 2 } }, { "GMT-06 Central America", "CAST", "", 360, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT-06 Central", "CST", "CDT", 360, -60, { 11, 1, 0, 2 }, { 3, 2, 0, 2 } },
    { "GMT-06 Mexico City", "MST", "MDT", 360, -60, { 11, 1, 0, 2 }, { 3, 2, 0, 2 } }, { "GMT-06 Saskatchewan", "CCST", "", 360, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT-05 Eastern", "EST", "EDT", 300, -60, { 11, 1, 0, 2 }, { 3, 2, 0, 2 } },
    { "GMT-05 Bogota", "SPST", "", 300, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT-04 Atlantic", "AST", "ADT", 240, -60, { 11, 1, 0, 2 }, { 3, 2, 0, 2 } }, { "GMT-04 Caracas", "SWST", "", 240, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { "GMT-04 Santiago", "PSST", "PSDT", 240, -60, { 3, 2, 6, 0 }, { 10, 2, 6, 0 } }, { "GMT-03:30 Newfoundland", "NST", "NDT", 210, -60, { 11, 1, 0, 2 }, { 3, 2, 0, 2 } }, { "GMT-03 Brasilia", "ESST", "ESDT", 180, -60, { 2, 2, 0, 2 }, { 10, 3, 0, 2 } },
    { "GMT-03 Buenos Aires", "SEST", "", 180, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT-03 Greenland", "GST", "GDT", 180, -60, { 11, 1, 0, 2 }, { 3, 2, 0, 2 } }, { "GMT-02 Mid-Atlantic", "MAST", "MADT", 120, -60, { 9, 5, 0, 2 }, { 3, 5, 0, 2 } },
    { "GMT-01 Azores", "AST", "ADT", 60, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } }, { "GMT-01 Cape Verde Is.", "WAT", "", 60, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+00 Casablanca", "GST", "", 0, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { "GMT+00 London", "GMT", "BST", 0, -60, { 10, 5, 0, 2 }, { 3, 5, 0, 1 } }, { "GMT+01 Berlin", "WEST", "WEDT", -60, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } }, { "GMT+01 Belgrade", "CEST", "CEDT", -60, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } },
    { "GMT+01 Paris", "RST", "RDT", -60, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } }, { "GMT+01 Sarajevo", "SCST", "SCDT", -60, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } }, { "GMT+01 W. Central Africa", "WAST", "", -60, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { "GMT+02 Athens", "GTST", "GTDT", -120, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } }, { "GMT+02 Bucharest", "EEST", "EEDT", -120, -60, { 9, 5, 0, 1 }, { 3, 5, 0, 0 } }, { "GMT+02 Cairo", "EST", "EDT", -120, -60, { 9, 5, 3, 2 }, { 5, 1, 5, 2 } },
    { "GMT+02 Pretoria", "SAST", "", -120, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+02 Helsinki", "FLST", "FLDT", -120, -60, { 10, 5, 0, 4 }, { 3, 5, 0, 3 } }, { "GMT+02 Jerusalem", "JST", "", -120, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { "GMT+03 Baghdad", "AST", "ADT", -180, -60, { 10, 1, 0, 4 }, { 4, 1, 0, 3 } }, { "GMT+03 Kuwait", "AST", "", -180, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+03 Moscow", "RST", "RDT", -180, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } },
    { "GMT+03 Nairobi", "EAST", "", -180, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+03:30 Tehran", "IST", "IDT", -210, -60, { 9, 4, 2, 2 }, { 3, 1, 0, 2 } }, { "GMT+04 Abu Dhabi", "AST", "", -240, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { "GMT+04 Baku", "CST", "CDT", -240, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } }, { "GMT+04:30 Kabul", "AST", "", -270, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+05 Ekaterinburg", "EST", "EDT", -300, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } },
    { "GMT+05 Islamabad", "WAST", "", -300, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+05:30 New Delhi", "IST", "", -330, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+05:45 Kathmandu", "NST", "", -345, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { "GMT+06 Almaty", "NCST", "NCDT", -360, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } }, { "GMT+06 Dhaka", "CAST", "", -360, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+06 Sri Lanka", "SRST", "", -360, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { "GMT+06:30 Yangon", "MST", "", -390, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+07 Bangkok", "SAST", "", -420, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+07 Krasnoyarsk", "NAST", "NADT", -420, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } },
    { "GMT+08 Beijing", "CST", "", -480, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+08 Hong Kong SAR", "HKST", "", -480, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+08 Irkutsk", "NEST", "NEDT", -480, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } },
    { "GMT+08 Singapore", "MPST", "", -480, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+08 Perth", "AWST", "", -480, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+08 Taipei", "TST", "", -480, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { "GMT+09 Tokyo", "TST", "", -540, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+09 Seoul", "KST", "", -540, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+09 Yakutsk", "YST", "YDT", -540, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } },
    { "GMT+09:30 Adelaide", "ACST", "ACDT", -570, -60, { 3, 5, 0, 2 }, { 10, 5, 0, 2 } }, { "GMT+09:30 Darwin", "ACST", "", -570, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+10 Brisbane", "AEST", "", -600, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { "GMT+10 Sydney", "AEST", "AEDT", -600, -60, { 3, 5, 0, 2 }, { 10, 5, 0, 2 } }, { "GMT+10 Guam", "WPST", "", -600, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+10 Hobart", "TST", "TDT", -600, -60, { 3, 5, 0, 2 }, { 10, 1, 0, 2 } },
    { "GMT+10 Vladivostok", "VST", "VDT", -600, -60, { 10, 5, 0, 3 }, { 3, 5, 0, 2 } }, { "GMT+11 Solomon Islands", "CPST", "", -660, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+12 Auckland", "NZST", "NZDT", -720, -60, { 3, 3, 0, 2 }, { 10, 1, 0, 2 } },
    { "GMT+12 Fiji Islands", "FST", "", -720, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+13 Nuku'alofa", "TST", "", -780, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, { "GMT+14 Kiribati", "KST", "", -840, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
};
enum { ZONES = sizeof kZone / sizeof *kZone };
static int zone()
{
    int bias = 0; char std[5] = "", dlt[5] = ""; if (!get(USER, BIAS, &bias, 4)) return -1; get(USER, STD_NAME, std, 4); get(USER, DLT_NAME, dlt, 4); int near_ = -1;
    for (int i = 0; i < ZONES; i++) if (kZone[i].bias == bias) { if (!strcmp(kZone[i].std, std) && !strcmp(kZone[i].dlt, dlt)) return i; if (near_ < 0) near_ = i; } return near_;
}
static bool synced() { return net::live() == XONLINE_S_LOGON_CONNECTION_ESTABLISHED; }    // Xbox LIVE sets the clock then
static bool setClock(const SYSTEMTIME& t)                                               // local time; twice, because the first step may cross the border of summer time
{
    if (!real) return true; bool ok = NtSetSystemTime != NULL; for (int i = 0; i < 2 && ok; i++) { SYSTEMTIME is; FILETIME want, local, all; GetLocalTime(&is); GetSystemTimeAsFileTime(&all); if (!SystemTimeToFileTime(&t, &want) || !SystemTimeToFileTime(&is, &local)) return false; ULARGE_INTEGER a, b, c; a.HighPart = want.dwHighDateTime; a.LowPart = want.dwLowDateTime; b.HighPart = local.dwHighDateTime; b.LowPart = local.dwLowDateTime; c.HighPart = all.dwHighDateTime; c.LowPart = all.dwLowDateTime; c.QuadPart += a.QuadPart - b.QuadPart; all.dwHighDateTime = c.HighPart; all.dwLowDateTime = c.LowPart; ok = NtSetSystemTime(&all, NULL) >= 0; } return ok;
}
static bool setZone(int i)
{
    if (i < 0 || i >= ZONES) return false; const Zone& z = kZone[i]; SYSTEMTIME t; GetLocalTime(&t); const int bias = z.bias, zero = 0, summer = z.summer; char std[4] = { 0 }, dlt[4] = { 0 }; memcpy(std, z.std, min(strlen(z.std), 4u)); memcpy(dlt, z.dlt, min(strlen(z.dlt), 4u));
    const bool ok = put(USER, BIAS, &bias, 4) && put(USER, STD_NAME, std, 4) && put(USER, DLT_NAME, dlt, 4) && put(USER, STD_DATE, z.winterAt, 4) && put(USER, DLT_DATE, z.summerAt, 4) && put(USER, STD_BIAS, &zero, 4) && put(USER, DLT_BIAS, &summer, 4) && flags(NO_DST, z.summer ? 0 : NO_DST);
    if (ok && !synced()) setClock(t); return ok;                                          // without Xbox LIVE the time on the clock stays what it was
}
static const struct { const char* name; BYTE id; } kCountry[] = {
    { "Australia", 6 }, { "Austria", 5 }, { "Belgium", 8 }, { "Brazil", 13 }, { "Canada", 16 }, { "Chile", 19 }, { "China", 20 }, { "Colombia", 21 }, { "Czech Republic", 23 }, { "Denmark", 25 }, { "Finland", 32 }, { "France", 34 }, { "Germany", 24 }, { "Greece", 37 }, { "Hong Kong SAR", 39 }, { "Hungary", 42 }, { "India", 46 }, { "Ireland", 44 }, { "Italy", 50 }, { "Japan", 53 }, { "Korea", 56 }, { "Mexico", 71 }, { "Netherlands", 74 }, { "New Zealand", 76 }, { "Norway", 75 }, { "Poland", 82 }, { "Portugal", 84 }, { "Russia", 88 }, { "Singapore", 91 }, { "Slovakia", 93 }, { "South Africa", 109 }, { "Spain", 31 }, { "Sweden", 90 }, { "Switzerland", 18 }, { "Taiwan", 101 }, { "United Kingdom", 35 }, { "United States", 103 } };
static const struct { const char* name; BYTE id; } kLanguage[] = { { "English", 1 }, { "Espa\xC3\xB1ol", 5 }, { "Fran\xC3\xA7""ais", 4 }, { "Deutsch", 3 }, { "Italiano", 6 }, { "Portugu\xC3\xAAs", 9 }, { "Polski", 11 }, { "Russian", 12 }, { "Svenska", 13 }, { "T\xC3\xBCrk\xC3\xA7""e", 14 }, { "Norsk", 15 }, { "Nederlands", 16 }, { "Japanese", 2 }, { "Korean", 7 }, { "Chinese, Traditional", 8 }, { "Chinese, Simplified", 17 } };
enum { COUNTRIES = sizeof kCountry / sizeof *kCountry, LANGUAGES = sizeof kLanguage / sizeof *kLanguage };

// ---- one choice out of a few
enum { DISPLAY = 300, SOUND, CLOCK, SHUTDOWN, DATE, FIRST, FORMAT = FIRST, BLACK, DIGITAL, EFFECTS, HOURS, ZONE, SUMMER, TONGUE, PLACE, STARTUP, POWER, DOWNLOADS, DIM_, REMOTE, BRIGHT, LIGHT, FLICKER, LAST, VISION = 450 };
static const char *const kFormat[] = { "Normal", "Widescreen" }, *const kBlack[] = { "Standard", "Intermediate", "Expanded" }, *const kDigital[] = { "Digital Stereo", "Dolby Digital 5.1", "Dolby Digital with WMA Pro" }, *const kEffects[] = { "Enable Sound Effects", "Disable Sound Effects" }, *const kHours[] = { "12-Hour Clock", "24-Hour Clock" }, *const kOff[] = { "Off", "On" }, *const kStart[] = { "Disc", "Xbox Dashboard", "Media Center" }, *const kEnable[] = { "Disable", "Enable" }, *const kRemote[] = { "All Channels", "Xbox 360 Media Remote" },
    *const kBright[] = { "Auto (Default)", "Dark Wall", "Light Wall" }, *const kLight[] = { "Auto (Default)", "Incandescent", "Fluorescent", "Daylight" }, *const kFlicker[] = { "Auto (Default)", "On", "Off" };   // the Xbox LIVE Vision camera, two bits each
static const struct Choice { const char *title, *tip; int count; const char* const* names; bool later; } kChoice[] = {
    { "Screen Format", "Match the shape of your TV.", 2, kFormat, true }, { "Reference Levels", "Match the black level of your TV. A wrong choice makes the picture too dark or too pale.", 3, kBlack, true }, { "Digital Output", "What the optical output and HDMI send to your receiver.", 3, kDigital, false },
    { "Sound Effects", "The sounds of the Guide and of the dashboard.", 2, kEffects, false }, { "Time Format", "How the time is shown.", 2, kHours, false }, { "Time Zone", "Where the console is.", ZONES, NULL, false }, { "Daylight Saving", "On lets the clock change to summer time by itself.", 2, kOff, false },
    { "Language", "The language of the Guide and of games that know it.", LANGUAGES, NULL, true }, { "Locale", "The country you are in. It counts for age ratings and wireless networks, not for the region of DVDs.", COUNTRIES, NULL, true }, { "Startup", "What starts when you turn the console on.", 3, kStart, false },
    { "Auto-Off", "Turns the console off after six hours without use.", 2, kEnable, false }, { "Background Downloads", "The console finishes your downloads after you turned it off.", 2, kEnable, false }, { "Screen Saver", "Darkens the picture when nobody uses the console.", 2, kEnable, false }, { "Remote Control", "Which remotes the console listens to.", 2, kRemote, false },
    { "Brightness", "What is behind you.", 3, kBright, false }, { "Lighting", "The light in your room.", 4, kLight, false }, { "Fluorescent Anti-Flicker", "Against stripes under fluorescent light.", 3, kFlicker, false } };
C_ASSERT(sizeof kChoice / sizeof *kChoice == LAST - FIRST);
static int levelShift() { DWORD k = HalGetCurrentAVPack ? HalGetCurrentAVPack() : 0; if (k == 8) k = 4; return k > 8 ? -1 : (int)k * 2; }
static DWORD camera() { DWORD v = 0; if (!get(CONSOLE_, 4, &v, 4) || (v & 255) != 1) v = 1; return v; }
static int now(int kind)                                                                 // which one is chosen, -1 = not known
{
    const DWORD f = number(FLAGS); WORD w = 0;
    switch (kind)
    {
    case FORMAT: return number(VIDEO) & WIDE ? 1 : 0; case BLACK: { const int s = levelShift(); if (s < 0) return -1; const DWORD v = number(LEVELS) >> s & 3; return v == 1 ? 2 : v == 2 ? 1 : 0; }
    case DIGITAL: { const DWORD v = number(AUDIO); return v & 0x20000 ? 2 : v & 0x10000 ? 1 : 0; } case EFFECTS: return f & NO_EFFECTS ? 1 : 0; case HOURS: return f & CLOCK24 ? 1 : 0; case ZONE: return zone(); case SUMMER: return f & NO_DST ? 0 : 1;
    case TONGUE: { const DWORD v = number(LANGUAGE); for (int i = 0; i < LANGUAGES; i++) if (kLanguage[i].id == v || v == 10 && kLanguage[i].id == 17) return i; return -1; }
    case PLACE: { BYTE b = 0; get(USER, COUNTRY, &b, 1); for (int i = 0; i < COUNTRIES; i++) if (kCountry[i].id == b) return i; return -1; }
    case STARTUP: return f & START_DASH ? 1 : f & START_MEDIA ? 2 : f & START_TV ? -1 : 0; case POWER: return get(CONSOLE_, AUTO_OFF, &w, 2) ? (short)w > 0 : -1; case DOWNLOADS: return f & AWAKE ? 1 : 0; case DIM_: return get(CONSOLE_, SAVER, &w, 2) ? w != 0x1000 : -1;
    case REMOTE: { if (!console::HalSendSMCMessage) return -1; __declspec(align(16)) BYTE ask[16] = { 22 }, got[16] = { 0 }; console::HalSendSMCMessage(ask, got); return (got[1] & 15) == 15 ? 1 : 0; }
    case BRIGHT: case LIGHT: case FLICKER: { const int v = camera() >> (8 + 2 * (kind - BRIGHT)) & 3; return v < kChoice[kind - FIRST].count ? v : 0; }
    } return -1;
}
static const char* name(int kind, int i) { return i < 0 ? "" : kind == ZONE ? kZone[i].name : kind == TONGUE ? kLanguage[i].name : kind == PLACE ? kCountry[i].name : kChoice[kind - FIRST].names[i]; }
static const char* value(int kind) { const int i = now(kind); return i < 0 ? "" : kind == EFFECTS || kind == POWER || kind == DOWNLOADS || kind == DIM_ ? (kind == EFFECTS) == (i != 0) ? "Off" : "On" : name(kind, i); }
static bool set(int kind, int i)
{
    WORD w;
    switch (kind)
    {
    case FORMAT: { const DWORD v = number(VIDEO) & 0xFFEEFFFF | (i ? WIDE : 0); return put(USER, VIDEO, &v, 4); }
    case BLACK: { const int s = levelShift(); if (s < 0) return false; const DWORD v = number(LEVELS) & ~(3u << s) | (DWORD)(3 - i) << s; return put(USER, LEVELS, &v, 4); }
    case DIGITAL: { const DWORD v = number(AUDIO) & 0xFFFCFFFF | (i ? 0x10000 : 0) | (i == 2 ? 0x20000 : 0); if (!put(USER, AUDIO, &v, 4)) return false; if (real && XAudioSetSpeakerConfig) XAudioSetSpeakerConfig(v); return true; }
    case EFFECTS: if (!flags(NO_EFFECTS, i ? NO_EFFECTS : 0)) return false; if (real && XamMuteSound) XamMuteSound(i); return true;
    case HOURS: return flags(CLOCK24, i ? CLOCK24 : 0); case ZONE: return setZone(i);
    case SUMMER: { SYSTEMTIME t; GetLocalTime(&t); if (!flags(NO_DST, i ? 0 : NO_DST)) return false; if (!synced()) setClock(t); return true; }
    case TONGUE: { const DWORD v = kLanguage[i].id; return put(USER, LANGUAGE, &v, 4); }
    case PLACE: { const BYTE b = kCountry[i].id; static const BYTE twelve[] = { 16, 21, 37, 56, 71, 76, 91, 101, 103, 109 }; bool half = false; for (int k = 0; k < sizeof twelve; k++) if (twelve[k] == b) half = true; return put(USER, COUNTRY, &b, 1) && flags(CLOCK24, half ? 0 : CLOCK24); }   // the time format follows the country, as in the stock dashboard
    case STARTUP: return flags(START_DASH | START_MEDIA | START_TV, i == 1 ? START_DASH : i == 2 ? START_MEDIA : 0);
    case POWER: w = i ? 360 : 0; if (!put(CONSOLE_, AUTO_OFF, &w, 2)) return false; if (real && XamSetInactivityTimeFromConfig) XamSetInactivityTimeFromConfig(1); return true;
    case DOWNLOADS: return flags(AWAKE, i ? AWAKE : 0);
    case DIM_: w = i ? 10 : 0x1000; if (!put(CONSOLE_, SAVER, &w, 2)) return false; if (real && XamSetInactivityTimeFromConfig) XamSetInactivityTimeFromConfig(0); return true;
    case REMOTE: { if (!console::HalSendSMCMessage) return false; __declspec(align(16)) BYTE say[16] = { 0x95, (BYTE)(i ? 15 : 1) }; if (real) console::HalSendSMCMessage(say, NULL); return true; }
    case BRIGHT: case LIGHT: case FLICKER: { const int at = 8 + 2 * (kind - BRIGHT); const DWORD v = camera() & ~(3u << at) | (DWORD)i << at; return put(CONSOLE_, 4, &v, 4); }
    } return false;
}

// ---- screen resolution, step by step as the old dashboard does it (921C7098): the console is told to use the mode, the device is reset, the question stands for ten seconds; without a yes the
// same mode is tried with its other timings, then everything goes back. Only a yes is written to the settings
enum { MODES = 400 }; static const struct Mode { const char* name; short w, h; bool pc; } kMode[] = { { "Optimal Resolution", 0, 0, true }, { "480p", 640, 480, false }, { "720p", 1280, 720, false }, { "1080i", 1920, 1080, false }, { "1080p", 1920, -1080, false },
    { "848 x 480", 848, 480, true }, { "1024 x 768", 1024, 768, true }, { "1280 x 768", 1280, 768, true }, { "1280 x 1024", 1280, 1024, true }, { "1360 x 768", 1360, 768, true }, { "1440 x 900", 1440, 900, true }, { "1680 x 1050", 1680, 1050, true } };   // a height below 0 stands for progressive 1080 in the settings
enum { MODE_COUNT = sizeof kMode / sizeof *kMode };
static DWORD slotOf() { const DWORD k = XGetAVPack ? XGetAVPack() : 99; sys::logf("MODE cable %u\n", k); return k == 4 || k == 8 ? 19 : k == 6 ? 21 : k == 0 || k == 3 ? 20 : 0; }
static DWORD valueOf(const Mode& m) { return (DWORD)(WORD)m.w << 16 | (WORD)m.h; }
static void screenNow(char (&s)[64]) { XVIDEO_MODE v; XGetVideoMode(&v); if (v.dwDisplayHeight == 480 && !v.fIsWideScreen) strcpy_s(s, "480p"); else if (v.dwDisplayHeight == 720 || v.dwDisplayHeight == 1080) sprintf_s(s, "%u%s", v.dwDisplayHeight, v.fIsInterlaced ? "i" : "p"); else sprintf_s(s, "%u x %u", v.dwDisplayWidth, v.dwDisplayHeight); }
static struct { volatile LONG state; short w, h; BYTE timing; bool ok; } order_;          // from the worker to the render thread: 1 wanted, 3 which modes are there, 2 done
static struct { short w, h; BYTE timing; } held; static bool takes[MODE_COUNT];           // held: the mode that is on without being the console's setting; takes: what the console accepts with this cable and screen
// The kernel's own list of what can be shown now. Over HDMI it goes by what the screen says about itself (its EDID), over the other cables by what the cable carries. Seen in the kernel of 17559 (800C3948)
struct Shown { WORD size, w, h, other; float hz; DWORD flags, clock; };                  // flags & 4: interlaced
KRNL_PROC(624, DWORD, (BOOL (WINAPI* each)(const Shown*, void*), void* mine), VdEnumerateVideoModes);
static Shown shown[96]; static int shownCount; static BOOL WINAPI listed(const Shown* p, void*) { if (shownCount < 96 && p->size >= sizeof(Shown) - 2) memcpy(&shown[shownCount++], p, sizeof(Shown) - 2); return TRUE; }
static bool canShow(const Mode& m)
{
    for (int i = 0; i < shownCount; i++) { const Shown& q = shown[i]; if (q.hz < 58) continue; if (m.h == 480 && m.w == 640 ? q.h == 480 && (q.w == 640 || q.w == 720) && !(q.flags & 4) : q.w == m.w && q.h == abs(m.h) && (abs(m.h) != 1080 || (m.h > 0) == ((q.flags & 4) != 0))) return true; } return false;
}
static DWORD demand(short w, short h, BYTE timing) { Timing t = { sizeof(Timing) }; t.which = timing; return w ? VdSetDisplayModeOverride(w, abs(h), 59.94f, h == 1080 ? 1 : 2, &t) : VdSetDisplayModeOverride(0, 0, 0, 0, NULL); }
static volatile DWORD moved;                                                            // when the resolution last changed; 0: never
static void picture()                                                                    // the device for the mode the console has now; what Jupiter draws keeps its size, the console scales it
{
    XVIDEO_MODE v; XGetVideoMode(&v); const DWORD sw = v.dwDisplayWidth, sh = shownHeight(sw, v.dwDisplayHeight, v.fIsWideScreen != 0); moved = GetTickCount() | 1; dev->BlockUntilIdle(); D3DVIDEO_SCALER_PARAMETERS& k = pp.VideoScalerParameters; ZeroMemory(&k, sizeof k); k.ScalerSourceRect.x2 = outW; k.ScalerSourceRect.y2 = outH; k.ScaledOutputWidth = sw; k.ScaledOutputHeight = sh;
    const HRESULT e = dev->Reset(&pp); dev->SetSwapMode(ahead = true); dev->SetSwapCallback(onSwap); sys::logf("MODE reset %08X: output %u x %u%s, %.2f Hz, picture %d x %d scaled to %u x %u\n", e, v.dwDisplayWidth, v.dwDisplayHeight, v.fIsInterlaced ? "i" : "p", v.RefreshRate, outW, outH, sw, sh);
}
static void frame()                                                                      // render thread, between two pictures
{
    if (order_.state == 3) { shownCount = 0; if (VdEnumerateVideoModes) VdEnumerateVideoModes(listed, NULL); for (int i = 1; i < MODE_COUNT; i++) { takes[i] = demand(kMode[i].w, kMode[i].h, 0) != 0 && (!shownCount || canShow(kMode[i])); demand(0, 0, 0); if (takes[i]) sys::logf("MODE %s can be shown\n", kMode[i].name); } takes[0] = true; if (held.w) demand(held.w, held.h, held.timing); __lwsync(); order_.state = 2; return; }   // asking changes nothing on the screen: a mode counts when the device is reset
    if (order_.state != 1) return; __lwsync(); order_.ok = demand(order_.w, order_.h, order_.timing) != 0 || !order_.w; if (order_.w) sys::logf("MODE %d x %d, timing %u: %s\n", order_.w, order_.h, order_.timing, order_.ok ? "taken" : "refused"); held.w = order_.ok ? order_.w : 0; held.h = order_.h; held.timing = order_.timing;
    if (order_.ok) picture(); __lwsync(); order_.state = 2;
}
static void ask() { order_.state = 3; while (order_.state != 2) Sleep(5); __lwsync(); order_.state = 0; }
static bool screen(short w, short h, BYTE timing) { order_.w = w; order_.h = h; order_.timing = timing; __lwsync(); order_.state = 1; while (order_.state != 2) Sleep(5); __lwsync(); order_.state = 0; return order_.ok; }
static bool pickMode(const Mode& m)                                                      // worker thread; false = nothing changed
{
    const DWORD slot = slotOf(), value = valueOf(m), cable = XGetAVPack ? XGetAVPack() : 0; if (!slot || !VdSetDisplayModeOverride) return false; if (!m.w) { if (!put(USER, (WORD)slot, &value, 4)) return false; screen(0, 0, 0); return true; }   // optimal: what the screen itself asks for
    for (BYTE t = 0; t < (slot == 20 ? 1 : 16); t++)
    {
        if (!screen(m.w, m.h, t)) { if (!t) shell::toast("Your screen does not take this resolution"); break; } if (shell::ask("Your display settings have changed. Do you want to keep the new settings? Without an answer the old ones come back.", "Yes, keep these settings", "No, try again", false, 16000))
        {
            const int shift = (cable == 8 ? 4 : cable) * 2; DWORD all = number(43); if (t < 4) { all = all & ~(3u << shift) | (DWORD)t << shift; put(USER, 43, &all, 4); } const bool ok = put(USER, (WORD)slot, &value, 4); if (!ok) { screen(0, 0, 0); shell::toast("The console did not take this setting"); } return ok;
        }
        screen(0, 0, 0);
    }
    screen(0, 0, 0); return false;
}

// ---- pages
static SYSTEMTIME edit; static bool wantDate; static const char* const kPart[] = { "Year", "Month", "Day", "Hour", "Minute" };
static Row* link(Page& p, const char* name, DWORD kind, const char* detail) { Row* r = p.add(name, "%s", detail); r->id = kind; r->flags = shell::PAGE; return r; }
static void choices(Page& p, int kind) { link(p, kChoice[kind - FIRST].title, kind, value(kind)); }
static int daysIn(int y, int m) { static const BYTE d[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; return m == 2 && !(y & 3) ? 29 : d[m - 1]; }   // 2000 to 2099
static void clockText(char (&s)[64]) { SYSTEMTIME t; GetLocalTime(&t); if (now(HOURS)) sprintf_s(s, "%04u-%02u-%02u, %u:%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute); else sprintf_s(s, "%04u-%02u-%02u, %u:%02u %s", t.wYear, t.wMonth, t.wDay, t.wHour % 12 ? t.wHour % 12 : 12, t.wMinute, t.wHour < 12 ? "AM" : "PM"); }
static bool fill(Page& p)
{
    char s[64]; if (p.kind == MODES)
    {
        strcpy_s(p.title, "Screen Resolution"); strcpy_s(p.a, "Select"); strcpy_s(p.tip, "Pick what your screen can show. You are asked whether the picture is right before it is kept."); const DWORD slot = slotOf(), is = slot ? number((WORD)slot) : 0; const bool pc = slot != 20;
        if (!slot) { strcpy_s(p.note, "Not with this cable"); return true; } if (VdSetDisplayModeOverride) ask(); for (int i = 0; i < MODE_COUNT; i++) { if (kMode[i].pc && !pc) continue; const bool me = is == valueOf(kMode[i]); if (!takes[i] && !me) continue; if (me) p.start = (short)p.count; p.add(kMode[i].name, me ? "Current setting" : "")->id = 1000 + i; } return true;
    }
    if (p.kind == VISION) { strcpy_s(p.title, "Xbox LIVE Vision"); strcpy_s(p.a, "Select"); for (int i = BRIGHT; i < LAST; i++) choices(p, i); return true; }
    if (p.kind < DISPLAY || p.kind >= LAST) return false; strcpy_s(p.a, "Select");
    switch (p.kind)
    {
    case DISPLAY: { strcpy_s(p.title, "Display"); XVIDEO_MODE v; XGetVideoMode(&v); screenNow(s); link(p, "Screen Resolution", MODES, s); if (v.dwDisplayHeight < 720) choices(p, FORMAT); choices(p, BLACK); return true; }
    case SOUND: strcpy_s(p.title, "Audio"); choices(p, DIGITAL); choices(p, EFFECTS); return true;
    case CLOCK: strcpy_s(p.title, "Clock"); clockText(s); link(p, "Date and Time", DATE, s); choices(p, HOURS); choices(p, ZONE); choices(p, SUMMER); return true;
    case SHUTDOWN: strcpy_s(p.title, "Shutdown"); choices(p, POWER); choices(p, DOWNLOADS); return true;
    case DATE:
        strcpy_s(p.title, "Date and Time"); if (synced()) { strcpy_s(p.note, "Xbox LIVE sets the clock while you are connected"); return true; } if (wantDate) { GetLocalTime(&edit); wantDate = false; }
        for (int i = 0; i < 5; i++) { p.add(kPart[i], "%02u", i == 0 ? edit.wYear : i == 1 ? edit.wMonth : i == 2 ? edit.wDay : i == 3 ? edit.wHour : edit.wMinute)->id = 10 + i; } p.add("Set the clock")->id = 20; strcpy_s(p.a, "Up"); strcpy_s(p.x, "Down"); return true;
    }
    const Choice& c = kChoice[p.kind - FIRST]; strcpy_s(p.title, c.title); strcpy_s(p.tip, c.tip); const int is = now(p.kind); p.start = (short)max(is, 0); for (int i = 0; i < c.count; i++) { Row* r = p.add(name(p.kind, i), i == is ? "Current setting" : ""); r->id = 1000 + i; r->data = i == is; } return true;
}
static bool act(const Page& p, int row, WORD button, shell::Result& r)
{
    if (p.kind == MODES)
    {
        r = shell::STAY; if (row < 0 || button != XINPUT_GAMEPAD_A || p.rows[row].id < 1000) return true; r = pickMode(kMode[p.rows[row].id - 1000]) ? shell::BACK : shell::REFRESH; return true;
    }
    if (p.kind < DISPLAY || p.kind >= LAST) return false; r = shell::STAY; if (row < 0) return true; const DWORD id = p.rows[row].id; const bool a = button == XINPUT_GAMEPAD_A, x = button == XINPUT_GAMEPAD_X;
    if (p.kind == DATE)
    {
        if (id >= 10 && id < 15 && (a || x)) { WORD& v = id == 10 ? edit.wYear : id == 11 ? edit.wMonth : id == 12 ? edit.wDay : id == 13 ? edit.wHour : edit.wMinute; const int low = id == 10 ? 2005 : id < 13 ? 1 : 0, high = id == 10 ? 2099 : id == 11 ? 12 : id == 12 ? daysIn(edit.wYear, edit.wMonth) : id == 13 ? 23 : 59; v = (WORD)(a ? v >= high ? low : v + 1 : v <= low ? high : v - 1); edit.wDay = (WORD)min((int)edit.wDay, daysIn(edit.wYear, edit.wMonth)); r = shell::REFRESH; return true; }
        if (id == 20 && a) { edit.wSecond = edit.wMilliseconds = 0; if (setClock(edit)) { shell::toast("The clock is set"); r = shell::BACK; } else shell::toast("The clock could not be set"); } return true;
    }
    if (p.kind < FIRST || !a || id < 1000) return true; const int i = id - 1000; if (i == now(p.kind)) { r = shell::BACK; return true; }
    if (p.kind == PLACE && family()) { shell::toast("The locale can't change while Family Settings are on"); return true; }
    if (p.kind == DOWNLOADS && i && !shell::ask("The console stays on after you turn it off, until your downloads are finished. Its light blinks meanwhile.", "Enable")) return true;
    if (!set(p.kind, i)) { shell::toast("The console did not take this setting"); return true; } if (kChoice[p.kind - FIRST].later) shell::toast("Saved. It counts after the next restart"); r = shell::BACK; return true;
}
static void open(const Page&, int, char*) { wantDate = true; }
#ifdef TEST_CHANGE
static void test()                                                                       // each setting is written back exactly as it is. Never the family settings: a fault there could lock the user out
{
    static const struct { WORD c, s, n; const char* what; } k[] = { { USER, BIAS, 4, "time zone" }, { USER, STD_NAME, 4, "zone name" }, { USER, DLT_NAME, 4, "summer name" }, { USER, STD_DATE, 4, "winter time" }, { USER, DLT_DATE, 4, "summer time" }, { USER, STD_BIAS, 4, "winter shift" }, { USER, DLT_BIAS, 4, "summer shift" }, { USER, LANGUAGE, 4, "language" }, { USER, VIDEO, 4, "video" }, { USER, AUDIO, 4, "audio" }, { USER, FLAGS, 4, "flags" }, { USER, COUNTRY, 1, "country" }, { USER, LEVELS, 4, "levels" }, { CONSOLE_, SAVER, 2, "screen saver" }, { CONSOLE_, AUTO_OFF, 2, "auto-off" }, { CONSOLE_, 4, 4, "camera" }, { USER, 19, 4, "resolution" }, { USER, 43, 4, "timing" } };
    for (int i = 0; i < sizeof k / sizeof *k; i++) { BYTE a[64] = { 0 }, b[64] = { 0 }; const bool ok = config(k[i].c, k[i].s, a, k[i].n); const LONG e = ok && ExSetXConfigSetting ? ExSetXConfigSetting(k[i].c, k[i].s, a, k[i].n) : -1; const bool same = config(k[i].c, k[i].s, b, k[i].n) && !memcmp(a, b, 64); sys::logf("CHANGE %s: read %d, write %08X, same %d, %02X%02X%02X%02X\n", k[i].what, ok, e, same, a[0], a[1], a[2], a[3]); }
    for (int i = FIRST; i < LAST; i++) sys::logf("CHANGE %s = %s\n", kChoice[i - FIRST].title, name(i, now(i)));
}
#endif
}
