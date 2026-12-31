// The network settings of the console: the record of 492 bytes the old dashboard loads, changes and saves (92252298 and the functions after it). Wireless networks are not in it: joining one stays with the stock dashboard.
#pragma once
namespace lan
{
using shell::Page; using shell::Row;
// both answer 1 when it worked, 0 when not
XAM_PROC(101, int, (DWORD caller, void* config), XnpLoadConfigParams);
XAM_PROC(102, int, (DWORD caller, const void* config), XnpSaveConfigParams);
#pragma pack(push, 1)
struct Config { BYTE head[76]; WORD flags; BYTE mac[6]; DWORD address, mask, gateway, dns[2]; char host[40], user[64], word[64], second[40], first[40]; BYTE rest[140]; };
#pragma pack(pop)
C_ASSERT(sizeof(Config) == 492); C_ASSERT(offsetof(Config, address) == 84); C_ASSERT(offsetof(Config, host) == 104); C_ASSERT(offsetof(Config, user) == 144);
enum { OTHER_MAC = 1, PPPOE = 2, FIXED = 4, OWN_DNS = 8, HOST = 16 }; enum { EDIT = 600 }; enum { ID_IP = 1, ID_ADDRESS, ID_MASK, ID_GATEWAY, ID_DNS, ID_DNS1, ID_DNS2, ID_HOST, ID_PPPOE, ID_USER, ID_WORD, ID_MAC, ID_MACTEXT, ID_SAVE };
static Config edit, was; static bool have, wantLoad = true;
static bool load() { ZeroMemory(&was, sizeof was); have = XnpLoadConfigParams && XnpLoadConfigParams(1, &was); edit = was; sys::logf("LAN load %d: flags %04X, address %08X mask %08X gateway %08X dns %08X %08X\n", have, was.flags, was.address, was.mask, was.gateway, was.dns[0], was.dns[1]); return have; }
static const char* dotted(DWORD a) { static char s[4][20]; static int n; n = (n + 1) & 3; sprintf_s(s[n], "%u.%u.%u.%u", a >> 24, a >> 16 & 255, a >> 8 & 255, a & 255); return s[n]; }
static bool parse(const char* s, DWORD& a) { unsigned v[4]; char more; if (sscanf_s(s, "%u.%u.%u.%u%c", &v[0], &v[1], &v[2], &v[3], &more, 1) != 4) return false; a = 0; for (int i = 0; i < 4; i++) { if (v[i] > 255) return false; a = a << 8 | v[i]; } return true; }
static bool askAddress(const char* title, DWORD& a) { char s[64]; if (!shell::keyboard(XUSER_INDEX_ANY, title, dotted(a), s, 16)) return false; DWORD n; if (!parse(s, n)) { shell::toast("Four numbers from 0 to 255 with dots between them"); return false; } a = n; return true; }
static bool changed() { return memcmp(&edit, &was, sizeof edit) != 0; }
static const char* wrong()                                                               // what cannot work is not saved
{
    if (!(edit.flags & FIXED)) return NULL; const DWORD m = ~edit.mask; if (!edit.address || edit.address >> 24 == 127 || edit.address >> 24 >= 224) return "This IP address can't be used"; if (!edit.mask || m & (m + 1)) return "This subnet mask can't be used"; if ((edit.address & edit.mask) != (edit.gateway & edit.mask) || edit.gateway == edit.address) return "The gateway is not in the same network as the address"; if (!(edit.flags & OWN_DNS)) return "A fixed address needs DNS servers of its own"; return !edit.dns[0] ? "The first DNS server is missing" : NULL;
}
static bool save()
{
#if defined(TEST_PAD) || defined(TEST_DUMP)
    sys::logf("LAN save: only in memory\n"); was = edit; return true;
#else
    const Config before = was; if (!XnpSaveConfigParams || !XnpSaveConfigParams(1, &edit)) return false; Config is; ZeroMemory(&is, sizeof is); if (!XnpLoadConfigParams(1, &is) || is.flags != edit.flags || memcmp(is.mac, edit.mac, offsetof(Config, rest) - offsetof(Config, mac))) { XnpSaveConfigParams(1, &before); return false; } was = edit = is; return true;
#endif
}
static bool fill(Page& p)
{
    if (p.kind != EDIT) return false; strcpy_s(p.title, "Edit Settings"); strcpy_s(p.a, "Select"); if (wantLoad) { load(); wantLoad = false; } if (!have) { p.state = shell::FAILED; strcpy_s(p.note, "The network settings can't be read"); return true; }
    const WORD f = edit.flags; strcpy_s(p.tip, changed() ? "Not saved yet." : ""); p.add("IP Settings", f & FIXED ? "Manual" : "Automatic")->id = ID_IP; if (f & FIXED) { p.add("IP Address", "%s", dotted(edit.address))->id = ID_ADDRESS; p.add("Subnet Mask", "%s", dotted(edit.mask))->id = ID_MASK; p.add("Gateway", "%s", dotted(edit.gateway))->id = ID_GATEWAY; }
    p.add("DNS Settings", f & OWN_DNS ? "Manual" : "Automatic")->id = ID_DNS; if (f & OWN_DNS) { p.add("Primary DNS Server", "%s", dotted(edit.dns[0]))->id = ID_DNS1; p.add("Secondary DNS Server", "%s", dotted(edit.dns[1]))->id = ID_DNS2; }
    p.add("DHCP Host Name", "%s", f & HOST ? edit.host : "Not set")->id = ID_HOST; p.add("PPPoE Settings", f & PPPOE ? "On" : "Off")->id = ID_PPPOE; if (f & PPPOE) { p.add("User Name", "%.50s", edit.user)->id = ID_USER; p.add("Password", edit.word[0] ? "Set" : "Not set")->id = ID_WORD; }
    p.add("Alternate MAC Address", f & OTHER_MAC ? "On" : "Off")->id = ID_MAC; if (f & OTHER_MAC) p.add("MAC Address", "%02X%02X%02X%02X%02X%02X", edit.mac[0], edit.mac[1], edit.mac[2], edit.mac[3], edit.mac[4], edit.mac[5])->id = ID_MACTEXT; Row* r = p.add("Save", changed() ? "Used after the next restart" : "Nothing has changed"); r->id = ID_SAVE; if (!changed()) r->flags = shell::DIM; return true;
}
static bool act(const Page& p, int row, WORD button, shell::Result& r)
{
    if (p.kind != EDIT) return false; r = shell::STAY; if (row < 0 || button != XINPUT_GAMEPAD_A || !have) return true; r = shell::REFRESH; char s[80]; WORD& f = edit.flags; net::Status n;
    switch (p.rows[row].id)
    {
    case ID_IP: f ^= FIXED; if (f & FIXED) { if (!edit.address && net::status(n) && n.address) { edit.address = n.address; edit.mask = n.mask; edit.gateway = n.gateway[0]; } if (!(f & OWN_DNS)) { f |= OWN_DNS; if (!edit.dns[0] && net::status(n)) { edit.dns[0] = n.dns[0]; edit.dns[1] = n.dns[1]; } } } break;   // begins with what the router gave
    case ID_ADDRESS: askAddress("IP Address", edit.address); break; case ID_MASK: askAddress("Subnet Mask", edit.mask); break; case ID_GATEWAY: askAddress("Gateway", edit.gateway); break;
    case ID_DNS: f ^= OWN_DNS; if (f & OWN_DNS && !edit.dns[0] && net::status(n)) { edit.dns[0] = n.dns[0]; edit.dns[1] = n.dns[1]; } break; case ID_DNS1: askAddress("Primary DNS Server", edit.dns[0]); break; case ID_DNS2: askAddress("Secondary DNS Server", edit.dns[1]); break;
    case ID_HOST: if (shell::keyboard(XUSER_INDEX_ANY, "DHCP Host Name", f & HOST ? edit.host : "", s, 40)) { ZeroMemory(edit.host, sizeof edit.host); strcpy_s(edit.host, s); f = s[0] ? f | HOST : f & ~HOST; } break;
    case ID_PPPOE: f ^= PPPOE; break; case ID_USER: if (shell::keyboard(XUSER_INDEX_ANY, "User Name", edit.user, s, 64)) { ZeroMemory(edit.user, sizeof edit.user); strcpy_s(edit.user, s); } break; case ID_WORD: if (shell::keyboard(XUSER_INDEX_ANY, "Password", "", s, 64)) { ZeroMemory(edit.word, sizeof edit.word); strcpy_s(edit.word, s); } break;
    case ID_MAC: f ^= OTHER_MAC; break; case ID_MACTEXT: { sprintf_s(s, "%02X%02X%02X%02X%02X%02X", edit.mac[0], edit.mac[1], edit.mac[2], edit.mac[3], edit.mac[4], edit.mac[5]); if (!shell::keyboard(XUSER_INDEX_ANY, "MAC Address, 12 signs from 0 to F", s, s, 14)) break; BYTE m[6]; bool ok = strlen(s) == 12; for (int i = 0; i < 6 && ok; i++) { unsigned v; char t[3] = { s[i * 2], s[i * 2 + 1], 0 }; ok = isxdigit((BYTE)t[0]) && isxdigit((BYTE)t[1]) && sscanf_s(t, "%x", &v) == 1; if (ok) m[i] = (BYTE)v; } if (ok && !(m[0] & 1)) memcpy(edit.mac, m, 6); else shell::toast("This MAC address can't be used"); } break;
    case ID_SAVE: { const char* w = wrong(); if (w) { shell::toast("%s", w); break; } if (!shell::ask("Save these network settings? They count after the next restart.", "Save")) { r = shell::STAY; break; } if (save()) { shell::toast("The network settings are saved"); r = shell::BACK; } else shell::toast("The console did not take these settings"); } break;
    default: r = shell::STAY;
    } return true;
}
#ifdef TEST_CHANGE
static void test() { if (!load()) return; const int e = XnpSaveConfigParams ? XnpSaveConfigParams(1, &was) : -1; Config b; ZeroMemory(&b, sizeof b); const int g = XnpLoadConfigParams(1, &b); net::Status n; const bool s = net::status(n); sys::logf("CHANGE network: write %d, read %d, same %d; in use %08X mask %08X gateway %08X\n", e, g, !memcmp(&b.flags, &was.flags, sizeof b - 76), s ? n.address : 0, s ? n.mask : 0, s ? n.gateway[0] : 0); }
#endif
}
