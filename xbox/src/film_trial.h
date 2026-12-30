// A record of what films show and cost, film.log. Only when a file log.txt or play.txt lies next to jupiter.xex; without them nothing here runs.
// log.txt: every film that is opened by hand gets a block of its own in film.log, added to what is there; above 4 MB the log becomes film-old.log and a new one begins. It may be empty, or say gpu 1 (with the GPU's time) or xav 0 (a try: the console's player is shut down completely after each of its films).
// play.txt: films tried without a hand on the pad. At the start it becomes played.txt, so the next start is a normal one.
// play.txt, a line each:   <start in s> <seconds> <file, jmhdd:\... or below game:\>   |  wait <s> before the first film  |  pause <s> in the scene between two  |  and for the films below it: stats 0/1 the statistics on
// the screen, gpu 0/1 the GPU's time (off unless asked for: the marks empty the GPU twice in every refresh), talk 0/1 debug text.  # is a remark.
// And for the film above it: at <s after its start> sound <n> | subtitles <n, 0 = off> | panel (opens and closes the list of tracks).
// film.log: the messages of Jupiter and its plugins, and for each second of a film what was shown and what it cost. A thread of its own writes it once a second. After a crash, and with play.txt also when the picture stands still for 20 s, the log is written and Jupiter starts again.
#pragma once
#include <xbdm.h>
namespace film_trial
{
static bool on, byHand; static DWORD t0; enum { LINES = 1024, LONG_ = 500, FILMS = 64 };
struct Line { volatile LONG full; DWORD at; char t[LONG_]; }; static Line* line; static volatile LONG next_, lost, beat, dead; static volatile LONG written;   // a ring; full goes up when the text is complete
static void put(const char* t)                                                           // any thread, never waits
{
    if (next_ - written > LINES - 16) { InterlockedIncrement(&lost); return; } Line& l = line[(InterlockedIncrement(&next_) - 1) & (LINES - 1)]; l.at = GetTickCount() - t0; strncpy_s(l.t, t, _TRUNCATE); int n = strlen(l.t); while (n && (l.t[n - 1] == '\n' || l.t[n - 1] == '\r')) l.t[--n] = 0; __lwsync(); InterlockedExchange(&l.full, 1);
}
static void say(const char* f, ...) { char t[LONG_]; va_list a; va_start(a, f); _vsnprintf_s(t, sizeof t, _TRUNCATE, f, a); va_end(a); put(t); }
static void trim() { WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExA("game:\\film.log", GetFileExInfoStandard, &d) || d.nFileSizeLow < 4 << 20) return; DeleteFileA("game:\\film-old.log"); MoveFileA("game:\\film.log", "game:\\film-old.log"); }
static void write()                                                                      // the log thread only
{
    static char b[65536]; int n = 0; for (;;)
    {
        Line& l = line[written & (LINES - 1)]; const bool have = written != next_ && l.full; if (have) { n += sprintf_s(b + n, sizeof b - n, "%7u  %s\r\n", l.at, l.t); __lwsync(); InterlockedExchange(&l.full, 0); written++; }
        if (!have && lost) { n += sprintf_s(b + n, sizeof b - n, "         %d LINES ARE MISSING HERE\r\n", InterlockedExchange(&lost, 0)); } if (n && (!have || n > (int)sizeof b - 2 * LONG_)) { trim(); HANDLE h = CreateFileA("game:\\film.log", GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL); if (h != INVALID_HANDLE_VALUE) { SetFilePointer(h, 0, NULL, FILE_END); DWORD g; WriteFile(h, b, n, &g, NULL); CloseHandle(h); } n = 0; } if (!have) return;
    }
}

// ---- the list
struct Item { char path[260]; DWORD from, seconds; bool stats, gpu, talk; }; static Item item[FILMS]; static int items, at; struct Act { int film; float at; int kind, n; bool done; }; static Act act[128]; static int acts;   // kind 0 sound, 1 subtitles, 2 the list on the screen
static DWORD firstWait = 10, between = 4;
static enum Stage { REST, ASKED, SEEN, OVER } stage; static DWORD stageAt, playsSince; static volatile LONG press_; static bool gpuOn;
static void readList(char* p)
{
    Item k; ZeroMemory(&k, sizeof k); k.talk = GetFileAttributesA("game:\\debug.txt") != 0xffffffff; char* more = NULL; for (char* l = strtok_s(p, "\r\n", &more); l; l = strtok_s(NULL, "\r\n", &more))
    {
        if ((BYTE)l[0] == 0xEF && (BYTE)l[1] == 0xBB) l += 3; while (*l == ' ' || *l == '\t') l++; for (int n = strlen(l); n && (l[n - 1] == ' ' || l[n - 1] == '\t'); ) l[--n] = 0; if (!*l || *l == '#') continue; DWORD v = 0;
        if (sscanf_s(l, "wait %u", &v) == 1) firstWait = v; else if (sscanf_s(l, "pause %u", &v) == 1) between = v; else if (sscanf_s(l, "stats %u", &v) == 1) k.stats = v != 0; else if (sscanf_s(l, "gpu %u", &v) == 1) k.gpu = v != 0; else if (sscanf_s(l, "talk %u", &v) == 1) k.talk = v != 0; else if (sscanf_s(l, "xav %u", &v) == 1) media_player::xav::whole = !v;
        else if (!_strnicmp(l, "at ", 3)) { float s = 0; int n = 0; char w[16] = ""; const int got = sscanf_s(l + 3, "%f %15s %d", &s, w, sizeof w, &n); const int kind = got < 2 ? -1 : !_stricmp(w, "sound") ? 0 : !_stricmp(w, "subtitles") ? 1 : !_stricmp(w, "panel") ? 2 : -1; if (kind < 0 || !items || kind < 2 && got < 3 || acts == sizeof act / sizeof *act) { say("play.txt: not understood: %.200s", l); continue; } Act& a = act[acts++]; a.film = items - 1; a.at = s; a.kind = kind; a.n = n; }
        else if (byHand) continue;
        else { char* e; k.from = strtoul(l, &e, 10); char* f = e; k.seconds = strtoul(f, &e, 10); if (e == f || !*e) { say("play.txt: not understood: %.200s", l); continue; } while (*e == ' ' || *e == '\t') e++; if (items == FILMS) { say("play.txt: more than %d films", FILMS); break; } if (strchr(e, ':')) strncpy_s(k.path, e, _TRUNCATE); else _snprintf_s(k.path, sizeof k.path, _TRUNCATE, "game:\\%s", e); item[items++] = k; }
    }
    if (byHand) gpuOn = k.gpu;
}
static bool engineThere() { bool any = false; EnterCriticalSection(&plugins::decDoor); for (int k = 0; k < plugins::DECODERS; k++) if (plugins::filmers[k].owner >= 0) any = true; LeaveCriticalSection(&plugins::decDoor); return any; }
static void worker()                                                                     // Jupiter's worker, about once a second: opens the next film as the list of films does (tab_media.h, showFilm)
{
    if (at >= items || stage != REST || !beat || media_view::fullscreen() || media_view::request || !film_memory::settled) return; const DWORD t = GetTickCount(); if (t - stageAt < (at ? between : firstWait) * 1000 || (!at && t - stageAt < 60000 && (!engineThere() || tab_media::searching()))) return;
    const Item& k = item[at]; char s[96]; tab_media::stem(s, sizeof s, k.path); if (GetFileAttributesA(k.path) == 0xffffffff) say("this file is not there, error %u", GetLastError()); MEMORYSTATUS m; GlobalMemoryStatus(&m);
    say("======== film %d of %d: %s from %u s for %u s, statistics %d, GPU time %d, debug text %d, %u MB free with the scene", at + 1, items, k.path, k.from, k.seconds, k.stats, k.gpu, k.talk, (UINT)(m.dwAvailPhys >> 20));
    media_view::nerds = k.stats; gpuOn = k.gpu; talks = k.talk; stageAt = t; playsSince = 0; __lwsync(); stage = ASKED; media_music::makeRoom(); media_view::openFilm(k.path, s, k.from);
}
static WORD button() { return (WORD)InterlockedExchange(&press_, 0); }                   // what the pad gets on top

// ---- the GPU's time for a refresh, from the player's first drawing to the finished screen. The GPU's wait for the screen is part of it: a clear that takes this wait first would hold up the decoding, and then refreshes are missed that are not missed without the measurement
static volatile DWORD gpuFrom, gpuLast; static volatile LONG gpuSum, gpuMost, gpuN; static bool marked;
static void WINAPI hit(DWORD k) { const DWORD t = __mftb32(); if (!k) { gpuFrom = t; return; } const LONG d = t - gpuFrom; gpuLast = d; gpuSum += d; gpuN++; if (d > gpuMost) gpuMost = d; }   // interrupt level, on the hardware thread that also reads it
static void gpuBegin() { marked = gpuOn && media_view::mode == media_view::FILM; if (marked) dev->InsertCallback(D3DCALLBACK_IDLE | D3DCALLBACK_CPU0, hit, 0); }
static void gpuEnd() { if (marked) dev->InsertCallback(D3DCALLBACK_IDLE | D3DCALLBACK_CPU0, hit, 1); marked = false; }

// ---- what a film shows and costs
struct Sum { int screens, missed, one, two, more, pictures; float cpu, cpuMost; }; static Sum now_, all; static float all_gpu, all_wait, all_own; static int leastReady, leastFree, told, shown0, dropped0, decoded0, lastDropped; static ULONGLONG lastPicture; static DWORD since, begun; static char who[280];
static const float kMs = 1000.0f / 49875000.0f;
static void second(DWORD t)
{
    using namespace media_player; using media_view::cost; const float s = (t - since) * .001f; since = t; JupiterFilmFigures f; const char* name = NULL; const bool ours = first::on && plugins::engineFigures(f, name); char a[320], w[280]; int dropped = 0, ready = -1;
    if (ours)
    {
        f.picture[sizeof f.picture - 1] = f.sound[sizeof f.sound - 1] = 0; _snprintf_s(w, sizeof w, _TRUNCATE, "played by the %s plugin: %s | %s, %d Hz, %d ch, %d kbit/s", name, f.picture, f.sound, f.rate, f.channels, f.kbits); dropped = f.dropped; ready = f.ready; static const char* const st[] = { "opening", "playing", "paused", "reading", "ended", "refused", "failed" };
        _snprintf_s(a, sizeof a, _TRUNCATE, "%s, shown %d, dropped %d, decoded %d | sound-picture %+.0f ms, dry %d | ready %d of %d, read %.1f s %.1f MB | decoding %.1f ms most %.1f", st[max(0, min(6, first::now.state))], f.shown - shown0, f.dropped - dropped0, f.decoded - decoded0, f.soundMinusPicture * 1000, f.dry, f.ready, f.queue, f.ahead, f.waiting / 1048576.0, f.ms, f.worst); shown0 = f.shown; decoded0 = f.decoded;
    }
    else if (!first::on && xav::player)
    {
        if (!xav::counts && FAILED(xav::player->GetStats(&xav::counts))) xav::counts = NULL; if (xav::counts) xav::counts->Refresh(); double d = 0, r = 0, b = 0; xav::count(XAVStatsTotalDroppedFrames, d); xav::count(XAVStatsActualFramesPerSecond, r); xav::count(XAVStatsBufferSec, b); dropped = (int)d;
        _snprintf_s(w, sizeof w, _TRUNCATE, "played by the CONSOLE's player: %s, gives %s | %s", xav::pictureIs[0], xav::pictureIs[1], xav::soundIs[0]); _snprintf_s(a, sizeof a, _TRUNCATE, "state %d, dropped %d, decoded %.1f/s | position - last picture %+.0f ms | read %.1f s", (int)xav::player->GetPlayerState(), dropped - dropped0, r, ((double)xav::status->GetPosition() - (double)xav::status->GetLastFrame()) * 1e-4, b);
    }
    else return;
    dropped0 = dropped; lastDropped = dropped; if (strncmp(w, who, 60)) { strcpy_s(who, w); say("%s", w); } char mix[60] = ""; if (xav::engine) { XAUDIO2_PERFORMANCE_DATA p; ZeroMemory(&p, sizeof p); xav::engine->GetPerformanceData(&p); if (p.TotalCyclesSinceLastQuery) sprintf_s(mix, "mixer %.1f%%, dropouts %u", p.AudioCyclesSinceLastQuery * 100.0 / p.TotalCyclesSinceLastQuery, p.GlitchesSinceEngineStarted); }
    const LONG n = InterlockedExchange(&gpuN, 0); const float g = n ? InterlockedExchange(&gpuSum, 0) * kMs / n : 0, gm = InterlockedExchange(&gpuMost, 0) * kMs; MEMORYSTATUS m; GlobalMemoryStatus(&m); const int mb = (int)(m.dwAvailPhys >> 20), c = max(1, now_.screens); char gpu[80] = "GPU not measured"; if (n) sprintf_s(gpu, "GPU with its wait for the screen %.1f ms most %.1f", g, gm);
    say("%7.2f s: %s", media_view::pos, a); say("           screens %d in %.2f s, new pictures %d, refreshes missed %d (one %d, two %d, more %d) | %s | swaps the GPU waited for %d | processor %.1f most %.1f: player %.1f most %.1f, Jupiter %.1f most %.1f | %s | %d MB free%s%s%s%s", now_.screens, s, now_.pictures, now_.missed, now_.one, now_.two, now_.more, gpu, (int)InterlockedExchange(&syncSwaps, 0), now_.cpu / c, now_.cpuMost, cost.wait / c, cost.waitMost, cost.own / c, cost.ownMost, mix, mb, shell::busy ? " | WORKER BUSY" : "", tab_media::searching() ? " | SEARCHING" : "", film_memory::running ? " | SCENE LOADING" : "", homebrew::ftp::FtpClients() ? " | FTP IN USE" : "");
    all.screens += now_.screens; all.missed += now_.missed; all.one += now_.one; all.two += now_.two; all.more += now_.more; all.pictures += now_.pictures; all.cpuMost = max(all.cpuMost, now_.cpuMost); all_gpu = max(all_gpu, gm); all_wait = max(all_wait, cost.waitMost); all_own = max(all_own, cost.ownMost); if (ready >= 0 && media_view::went && first::now.state == JUPITER_FILM_PLAYING) leastReady = min(leastReady, ready); leastFree = min(leastFree, mb); ZeroMemory(&now_, sizeof now_); ZeroMemory(&cost, sizeof cost);
}
static void probed()                                                                     // what the film has
{
    using media_view::tracks; say("plays after %.1f s; %.1f s long, %.1f MB, can jump %d", (GetTickCount() - begun) * .001, media_view::len, media_view::fileSize / 1048576.0, media_view::canSeek); media_view::learnTracks(true);
    for (int k = 0; k < 2; k++) { const char* const w = k ? "subtitles" : "sound track"; if (tracks.count[k] < 0) { say("%s: this player cannot say", w); continue; } say("%s: %d in the file", w, tracks.count[k]); for (int i = 0; i < tracks.count[k]; i++) { char a[160], b[120]; media_view::trackText(k, i, a, sizeof a, b, sizeof b); say("    %s | %s | code \"%s\"%s", a, b, tracks.t[k][i].language, tracks.t[k][i].chosen ? " <- CHOSEN" : ""); } }
}
static void changes(DWORD t)                                                             // what the user does: jumps, fast, pause, other tracks. A jump's time is from the button to the first picture there
{
    using namespace media_view; static bool jump, still_; static DWORD jumpAt, trackAt; static int fast; if (!went) { jump = still_ = false; fast = 0; trackAt = 0; return; }
    if (seeking && !jump) jumpAt = t; else if (!seeking && jump) say("           the jump took %u ms, now at %.2f s", t - jumpAt, pos); jump = seeking; if (rate != fast) { fast = rate; if (fast) say("           %s x%d at %.2f s", fast < 0 ? "back" : "forward", 1 << abs(fast), pos); else say("           normal speed at %.2f s", pos); } if (paused != still_) { still_ = paused; say("           %s at %.2f s", paused ? "paused" : "goes on", pos); }
    if (tracks.changed && t - tracks.changed > 1500 && tracks.changed != trackAt) { trackAt = tracks.changed; learnTracks(true); const int a = chosenTrack(0), b = chosenTrack(1); say("           1.5 s after the choice: sound track %d of %d, subtitles %d of %d (0 = none)", a + 1, tracks.count[0], b + 1, tracks.count[1]); }
}
static void screenIs() { XVIDEO_MODE v; XGetVideoMode(&v); say("Jupiter " JUPITER_VERSION ", drawn at %d x %d, the console is set to %u x %u%s, %.2f Hz, sound for %d speakers", outW, outH, v.dwDisplayWidth, v.dwDisplayHeight, v.fIsInterlaced ? "i" : "p", v.RefreshRate, plugins::speakers()); }
static void state()                                                                      // what an earlier film may have left behind
{
    using namespace media_player; DWORD every = 0; dev->GetRenderState(D3DRS_PRESENTINTERVAL, &every); say("state: low priority queues %u, console's player %s, a swap every %u (%08x)", D3DDevice_GetNumLowPriQueues(dev), xav::ready ? "started" : "not started", every == D3DPRESENT_INTERVAL_IMMEDIATE ? 0 : every, every); xav::modules("before this film");
    typedef HRESULT (__stdcall* List)(DWORD*, DWORD*); typedef HRESULT (__stdcall* About)(DWORD, DM_THREADINFOEX*); static const List list = (List)sys::proc("xbdm.xex", 15); static const About about = (About)sys::proc("xbdm.xex", 89); if (!list || !about) { say("threads: not known, this console has no debug monitor"); return; }
    static DWORD id[256]; DWORD n = 256; const HRESULT hr = list(id, &n); if (FAILED(hr)) { say("threads: not known, %08x", hr); return; } char t[LONG_ - 60]; int at_ = 0, seen = 0;   // threads that began in the console's own programs (below 82000000) are left out
    for (DWORD i = 0; i < n && i < 256; i++) { DM_THREADINFOEX x; ZeroMemory(&x, sizeof x); x.Size = sizeof x; if (FAILED(about(id[i], &x)) || (DWORD)x.StartAddress < 0x82000000) continue; seen++; at_ += sprintf_s(t + at_, sizeof t - at_, "  %08x on %u priority %d", (DWORD)x.StartAddress, x.CurrentProcessor, (int)x.Priority); if (at_ > (int)sizeof t - 48) { say("threads:%s", t); at_ = 0; } }
    if (at_) say("threads:%s", t); say("threads: %d of %u, each by the address it began at", seen, n);
}
static bool heads; static void head()                                                    // before the film is opened
{
    SYSTEMTIME n; GetLocalTime(&n); MEMORYSTATUS m; GlobalMemoryStatus(&m); if (byHand) { say(" "); say("======== %04d-%02d-%02d %02d:%02d:%02d  %s from %u s, %u MB free", n.wYear, n.wMonth, n.wDay, n.wHour, n.wMinute, n.wSecond, media_view::filmPath, media_view::startAt, (UINT)(m.dwAvailPhys >> 20)); screenIs(); }
    for (int i = 0; i < plugins::MOST; i++) if (plugins::all[i].state == plugins::ON_) say("plugin %s %s, built %s, %u bytes", plugins::all[i].name, plugins::all[i].version, plugins::all[i].built, plugins::all[i].size);
    state();
}
static void note(const char* t) { if (heads || media_view::mode == media_view::FILM) put(t); }   // by hand: only what belongs to a film
static void frame(int late, float cpuMs)                                                 // the drawing thread, at the beginning of every refresh. cpuMs: what the last one took, without the wait for the screen
{
    static bool film, first_ = true; if (first_) { first_ = false; stageAt = GetTickCount(); if (!byHand) screenIs(); } InterlockedIncrement(&beat); const DWORD t = GetTickCount(); const bool is = media_view::mode == media_view::FILM; static float past[4][3]; static int k; static bool seen; if (is) heads = false; else if (!heads && media_view::request == media_view::FILM) { heads = true; head(); }
    if (is && !film) { ZeroMemory(&now_, sizeof now_); ZeroMemory(&all, sizeof all); ZeroMemory(&media_view::cost, sizeof media_view::cost); ZeroMemory(past, sizeof past); all_gpu = all_wait = all_own = 0; leastReady = leastFree = 9999; told = shown0 = dropped0 = decoded0 = lastDropped = 0; lastPicture = 0; since = begun = t; who[0] = 0; seen = false; gpuSum = gpuMost = gpuN = 0; gpuLast = 0; InterlockedExchange(&syncSwaps, 0); }
    else if (is)
    {
        past[k][0] = cpuMs; past[k][1] = media_view::cost.lastWait; past[k][2] = gpuLast * kMs; k = (k + 1) & 3; now_.screens++; now_.cpu += cpuMs; now_.cpuMost = max(now_.cpuMost, cpuMs); if (media_view::player) { const ULONGLONG p = media_view::player->newest(); if (p != lastPicture) { lastPicture = p; now_.pictures++; } }
        if (late > 0) { now_.missed += late; if (late == 1) now_.one++; else if (late == 2) now_.two++; else now_.more++; if (media_view::went && told++ < 60) { char s[240]; int n = 0; for (int i = 0; i < 4; i++) { const float* q = past[(k + i) & 3]; n += sprintf_s(s + n, sizeof s - n, "  %.1f/%.1f/%.1f", q[0], q[1], q[2]); } say("           MISSED %d at %.2f s; the last four screens, processor/player/GPU in ms:%s", late, media_view::pos, s); } }
        changes(t); if (!seen && media_view::went) { seen = true; probed(); } if (t - since >= 1000 && media_view::player) second(t);
    }
    if (!is && film) { all.screens += now_.screens; all.pictures += now_.pictures; all.missed += now_.missed; all.one += now_.one; all.two += now_.two; all.more += now_.more; if (who[0]) say("-------- %.1f s: %d screens, %d new pictures, %d dropped, %d refreshes missed (one %d, two %d, more %d) | most: GPU %.1f ms (0 = not measured), processor %.1f, player %.1f, Jupiter %.1f | least: ready %d, free %d MB", (t - begun) * .001, all.screens, all.pictures, lastDropped, all.missed, all.one, all.two, all.more, all_gpu, all.cpuMost, all_wait, all_own, leastReady == 9999 ? -1 : leastReady, leastFree); else say("-------- closed, and no player ran for a second"); } film = is;
    if (at >= items) return; const DWORD d = t - stageAt; static DWORD pressed; const Item& i = item[at];
    if (stage == ASKED && is) stage = SEEN; else if (stage == ASKED && d > 20000) { say("the film did not open"); stage = OVER; }
    if (stage == SEEN) { if (!playsSince && media_view::went) playsSince = t | 1; if (playsSince) for (int n = 0; n < acts; n++) { Act& a = act[n]; if (a.done || a.film != at || t - playsSince < a.at * 1000 || !media_view::player || a.kind == 2 && press_) continue; a.done = true; if (a.kind == 2) { InterlockedExchange(&press_, XINPUT_GAMEPAD_BACK); continue; } media_view::learnTracks(true); if (!media_view::chooseTrack(a.kind, a.n - 1)) say("play.txt: %s %d cannot be chosen", a.kind ? "subtitles" : "sound track", a.n); }
        const bool enough = playsSince && t - playsSince >= i.seconds * 1000; if (!is && !media_view::request) stage = OVER; else if ((enough || d > i.seconds * 1000 + 45000) && t - pressed > 1000) { pressed = t; if (!enough) say("this film does not play: closed"); InterlockedExchange(&press_, XINPUT_GAMEPAD_B); } }
    if (stage == OVER) { stageAt = t; if (++at == items) say("======== DONE, %d films", items); __lwsync(); stage = REST; }
}

// ---- start and the log thread
static LONG WINAPI crashed(EXCEPTION_POINTERS* e) { if (!InterlockedExchange(&dead, 1)) { say("CRASH %08x at %08x from %08x, address %08x, thread %08x", e->ExceptionRecord->ExceptionCode, (DWORD)e->ExceptionRecord->ExceptionAddress, (DWORD)e->ContextRecord->Lr, e->ExceptionRecord->NumberParameters > 1 ? (DWORD)e->ExceptionRecord->ExceptionInformation[1] : 0, GetCurrentThreadId()); InterlockedExchange(&dead, 2); } for (;;) Sleep(1000); }
static DWORD WINAPI writer(void*)
{
    LONG was = 0; DWORD moved = GetTickCount(), last = 0; for (;;)
    {
        Sleep(250); const DWORD t = GetTickCount(); if (beat != was) { was = beat; moved = t; } static bool told_; if (t - moved < 1000) told_ = false; if (byHand && !told_ && sys::resting && was && t - moved > 5000) { told_ = true; say("THE PICTURE STANDS STILL for 5 s"); } const bool still = items && was && t - moved > 20000; if (still) say("STOOD STILL for 20 s, film %d", at + 1); const bool bad = still || dead == 2;
        if (bad || t - last >= 1000) { last = t; write(); } if (bad) { if (byHand && t - t0 < 60000) for (;;) Sleep(1000); /* a crash at every start must not go round for ever */ Sleep(500); char p[160]; XLaunchNewImage(power::self(p, sizeof p) ? p : "game:\\jupiter.xex", 0); }
    }
}
static void start()                                                                      // first thing in main
{
    HANDLE f = CreateFileA("game:\\play.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); const bool keeps = GetFileAttributesA("game:\\log.txt") != 0xffffffff; if (f == INVALID_HANDLE_VALUE) { if (!keeps) return; byHand = true; f = CreateFileA("game:\\log.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return; } static char list[16384]; DWORD n = 0; ReadFile(f, list, sizeof list - 1, &n, NULL); CloseHandle(f); list[n] = 0;
    line = (Line*)VirtualAlloc(NULL, LINES * sizeof(Line), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!line) return; if (!byHand) { DeleteFileA("game:\\played.txt"); if (!MoveFileA("game:\\play.txt", "game:\\played.txt") && !DeleteFileA("game:\\play.txt")) return; if (!keeps) DeleteFileA("game:\\film.log"); }   // it must not come again after a crash
    t0 = GetTickCount(); on = true; heard = byHand ? note : put; readList(list); if (!byHand) { tab_media::trial = worker; say("trial with %d films", items); } SetUnhandledExceptionFilter(crashed); HANDLE h = CreateThread(NULL, 64 * 1024, writer, NULL, CREATE_SUSPENDED, NULL); XSetThreadProcessor(h, 3); ResumeThread(h); CloseHandle(h);
}
}
