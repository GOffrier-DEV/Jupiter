// Test builds only (TEST_PLAYER): plays the songs in testdata\music through the Music pages' own code and prints what the player says: six pieces of one song in six formats, "Piece 1, ogg" and so on.
#pragma once
namespace tab_media
{
using namespace media_files;
static int wrong; static void check(bool ok, const char* what) { if (!ok) wrong++; sys::logf("%s %s\n", ok ? "PASS" : "FAIL", what); }
static bool until(const char* title, DWORD ms) { for (const DWORD t = GetTickCount(); GetTickCount() - t < ms; Sleep(20)) { media_music::poll(); if (!strncmp(media_music::title, title, strlen(title)) && media_music::state == XMP_STATE_PLAYING) return true; } return false; }
static void playerTest()
{
    static bool ran; if (ran || !now->done || !plugins::begun || now->songs.n < 6) return; ran = true; using namespace media_music; const int n = min(now->songs.n, (int)MOST_SONGS); for (int i = 0; i < n; i++) { picked[i] = &now->songs.at[i]; sys::logf("  song %d: %s, %s, %s, %u ms, track %u\n", i, picked[i]->title, picked[i]->artist, picked[i]->album, picked[i]->ms, picked[i]->track); }
#if TEST_PLAYER + 0 == 3                                                                 // plays whatever is there, for looking at the player with real names and covers
    shuffle = false; repeat = true; sys::logf("  play: %s\n", media_music::play(picked, n, 0) ? "refused" : "ok"); return;
#endif
    check(n == 6 && !strncmp(picked[0]->title, "Piece 1", 7) && !strncmp(picked[5]->title, "Piece 6", 7), "six songs with their tags, in order"); if (n != 6) { sys::logf("PLAYER done\n"); return; } shuffle = false; repeat = true;
#if TEST_PLAYER + 0 == 2                                                                 // only plays, for looking at the pages
    media_music::play(picked, n, 0); return;
#endif
    DWORD t = GetTickCount(); check(!media_music::play(picked, n, 0), "play"); check(until("Piece 1", 2000), "it plays, and the page knows the title"); sys::logf("  started after %u ms\n", GetTickCount() - t); check(until("Piece 2", 12000), "the next one by itself"); t = GetTickCount(); check(until("Piece 3", 12000), "and the next"); const DWORD ms = GetTickCount() - t; sys::logf("  after %u ms\n", ms); check(ms > 7800 && ms < 8250, "without a gap");
    toggle(); check(state == XMP_STATE_PAUSED && !media_decoded::playing, "pause"); Sleep(1500); check(!strncmp(title, "Piece 3", 7), "  the title stays"); toggle(); check(state == XMP_STATE_PLAYING, "go on"); Sleep(1500); skip(true); check(!strncmp(title, "Piece 4", 7), "next song"); Sleep(1500); skip(false); check(!strncmp(title, "Piece 3", 7), "previous song"); Sleep(800); skip(true); skip(true); skip(true); check(!strncmp(title, "Piece 6", 7), "three on, quickly"); Sleep(500); skip(true); check(!strncmp(title, "Piece 1", 7), "after the last the first"); Sleep(500);
    shuffle = true; behave(); check(!strncmp(title, "Piece 1", 7), "shuffle keeps the song"); int seen = 0; for (int i = 0; i < 6; i++) { seen |= 1 << (title[6] - '0'); skip(true); Sleep(150); } check(seen == 0x7E, "  and every song comes once"); shuffle = false; behave();
    makeRoom(); check(!media_decoded::playing && media_decoded::paused, "it makes room for a film"); Sleep(300); goOn(); check(state == XMP_STATE_PLAYING, "  and goes on"); for (int i = 0; i < plugins::MOST; i++) if (plugins::all[i].state == plugins::ON_ && !strcmp(plugins::all[i].file, "FFmpeg")) { plugins::stop(i, plugins::OFF); poll(); check(!media_decoded::active(), "the plugin is switched off while it plays"); check(media_music::play(picked, n, 0) != 0, "  then these cannot be played"); check(plugins::start(i), "  on again"); break; }
    check(!media_music::play(picked, n, 2) && until("Piece 3", 2000), "and it plays again"); Sleep(1000); stop(); check(state == XMP_STATE_IDLE && !loaded, "stop"); sys::logf("PLAYER done, %d wrong\n", wrong);
}
}
