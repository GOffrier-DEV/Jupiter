// Everything a Jupiter plugin needs. One file, C and C++, works with the Xbox 360 SDK's compiler. The guide is README.md next to it.
//
//   #include "jupiter_plugin.h"
//   JUPITER_PLUGIN("Hello", "1.0", "Your name", "MIT", "Says hello")
//   static void fill(JupiterView* v, void*) { jupiter::add(v, "Hello from a plugin"); }
//   static bool start() { jupiter::page(JUPITER_HOMEBREW, "Hello", fill); return true; }
//   static void stop() {}
//
// Rules: Jupiter calls a plugin on ONE thread, never the one that draws, so a callback may read files or wait for the user. A call marked (any thread)
// may also be made from threads of your own; stop() must end those. Text is Latin-1. Memory from one side is never freed by the other.
#ifndef JUPITER_PLUGIN_H
#define JUPITER_PLUGIN_H
#include <xtl.h>
#include <audiodefs.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#define JUPITER_API 5                                                   // goes up when something is added; 2: decoders, 3: surround and the sound of films, 4: films, 5: what the plugin knows about the film that plays. What exists never changes, so an old plugin keeps working, and Jupiter refuses a plugin that is newer than itself

enum { JUPITER_GAMES, JUPITER_HOMEBREW, JUPITER_MEDIA, JUPITER_PROFILE, JUPITER_SYSTEM, JUPITER_FILES };   // where a page appears: at the end of a tab, or in the file manager on the files it is for
enum { JUPITER_OPENS = 1, JUPITER_HOLD = 2, JUPITER_DIM = 4, JUPITER_SWITCH = 8, JUPITER_ON = 16, JUPITER_CAPTION = 32 };   // a row: opens a page of its own; needs A held; cannot be chosen; is a switch; the switch is on; is a caption between rows
enum { JUPITER_STAY, JUPITER_REFRESH, JUPITER_BACK, JUPITER_AWAY };     // what happens after a button: nothing; fill the page again; close it; another program is starting
enum { JUPITER_A = XINPUT_GAMEPAD_A, JUPITER_X = XINPUT_GAMEPAD_X, JUPITER_Y = XINPUT_GAMEPAD_Y };
enum { JUPITER_TOGGLE, JUPITER_CHOICE, JUPITER_NUMBER, JUPITER_TEXT };  // kinds of setting
enum { JUPITER_EVENT_SECOND, JUPITER_EVENT_TAB, JUPITER_EVENT_SETTING, JUPITER_EVENT_LEAVING };   // about once a second; another tab is shown (value = which); a setting was changed (text = its key); another program starts or the console goes off, be quick

typedef struct JupiterRow { char name[64], detail[64]; WORD flags; short image; DWORD id; ULONGLONG data; } JupiterRow;   // detail shows while the row is chosen. id: 1 to 65535, yours. data: yours. image: from jupiter::image, or -1

typedef struct JupiterView                                              // a page while it is filled or used
{
    DWORD size, id; ULONGLONG data; const char* arg;                    // which page: id 0 is the page itself. A page opened by a row has that row's id and data. arg: the file's path (JUPITER_FILES), or what open() wrote
    char title[48], note[160], tip[160], a[24], x[24], y[24];           // note: shown when there are no rows. tip: a quiet line at the bottom. a, x, y: what the buttons do in words, empty = nothing
    int failed, count; JupiterRow* rows;                                // failed = 1: the note is an error
} JupiterView;

typedef struct JupiterPage
{
    DWORD size; int place; const char* name; const char* files;         // files: for JUPITER_FILES, extensions like "txt;ini;log", or "*"
    const void* icon; DWORD iconBytes; void* user;                      // icon: a PNG, JPEG or BMP in memory. user: handed to every callback
    void (*detail)(char* text, int cap, void* user);                    // optional: the line below the name
    void (*fill)(JupiterView* v, void* user);                           // adds the rows. NULL: no page, the row itself is a button and act() is called with row = NULL
    int (*act)(const JupiterView* v, const JupiterRow* row, WORD button, void* user);   // A, X or Y was pressed
    void (*open)(const JupiterView* v, const JupiterRow* row, char* arg, void* user);   // optional: a JUPITER_OPENS row opens; write up to 260 bytes for the new page's arg
} JupiterPage;

typedef struct JupiterSetting { DWORD size; int kind; const char *key, *name; int low, high, first; const char* const* choices; const char* firstText; } JupiterSetting;   // first, firstText: the default. choices: high + 1 words

typedef struct JupiterStream { void* user; int (*read)(void* user, void* to, int bytes); long long (*seek)(void* user, long long to); long long size; const char* name; int speakers; } JupiterStream;   // the file a decoder reads. read: 0 = the end, -1 = error. seek: from the beginning; the new place or -1. Good until close(). speakers: 6 when the console plays surround, otherwise 2
typedef struct JupiterSound { DWORD size; int rate, channels, ms, track, disc; char title[128], artist[128], album[128], format[128]; } JupiterSound;   // rate up to 48000, channels 1, 2 or, when there are as many speakers, 6 (front left, right, centre, low, back left, right); ms 0 = not known; the texts may stay empty
typedef struct JupiterDecoder                                           // teaches the music player new formats. Called on threads of Jupiter's own, never two calls at once
{
    DWORD size; const char* name; const char* files; void* user;        // files: extensions like "ogg;ape;mpc". Such files appear under Media > Music
    void* (*open)(const JupiterStream* in, JupiterSound* about, void* user);   // NULL: not a file it can play
    int (*read)(void* sound, short* to, int frames);                    // 16 bit, channels interleaved. Returns how many frames, 0 at the end, -1 for an error
    int (*seek)(void* sound, int ms);                                   // optional
    void (*close)(void* sound);
} JupiterDecoder;

// Films. The console's own player opens and decodes what it can; for the rest Jupiter asks here. It is made of Media Foundation, so this is for those who know that: source() gives an IMFMediaSource
// for a file the player cannot open, decoder() an IMFTransform for a kind of sound it has no decoder for (kind: the first number of the sound's GUID). plugins/ffmpeg shows how
typedef struct JupiterFilmStats { DWORD size; int decodes, reads; char sound[96]; int channels; DWORD decodedMs, spentMs, soundWaitingMs, fileWaiting; } JupiterFilmStats;   // for "Stats for nerds". decodes, reads: the plugin decodes the sound, reads the file. sound: the format in words. channels: what comes out. decodedMs of sound took spentMs of work; soundWaitingMs, fileWaiting (bytes): what lies ready
typedef struct JupiterFilms { DWORD size; const char* name; void* user; void* (*source)(const char* path, void* user); void* (*decoder)(DWORD kind, void* user); int (*busy)(void* user); void (*stats)(JupiterFilmStats* s, void* user); } JupiterFilms;   // NULL: not this one. busy: something handed out is still in use, so the plugin must stay. stats (may be NULL): called while a film plays, on the thread that draws, so only copy numbers and never wait
typedef struct JupiterMf                                                // the player's functions for making its objects; IUnknown stands for the interface each really makes
{
    DWORD size; HRESULT (WINAPI* eventQueue)(IUnknown**); HRESULT (WINAPI* mediaType)(IUnknown**); HRESULT (WINAPI* audioType)(const WAVEFORMATEX*, IUnknown**); HRESULT (WINAPI* sample)(IUnknown**); HRESULT (WINAPI* buffer)(DWORD, IUnknown**);
    HRESULT (WINAPI* streamDescriptor)(DWORD id, DWORD types, IUnknown**, IUnknown**); HRESULT (WINAPI* presentation)(DWORD streams, IUnknown**, IUnknown**);
} JupiterMf;

typedef struct JupiterHost                                              // use the functions in "namespace jupiter" below; this is what they call
{
    DWORD size, api; void* self; const char *version, *folder;
    int (*page)(void* self, const JupiterPage* p); int (*setting)(void* self, const JupiterSetting* s); int (*listen)(void* self, void (*fn)(int event, int value, const char* text, void* user), void* user); int (*idle)(void* self, int (*fn)(void* user), void* user);
    JupiterRow* (*add)(JupiterView* v, const char* name, const char* detail);
    void (*log)(void* self, const char* text); void (*toast)(void* self, const char* text); void (*refresh)(void* self);
    int (*ask)(void* self, const char* text, const char* yes, const char* no, int hold); int (*progress)(void* self, const char* text, float part); void (*progressEnd)(void* self); int (*keyboard)(void* self, const char* title, const char* first, char* out, int cap);
    short (*image)(void* self, ULONGLONG key, const void* bytes, DWORD size); int (*launch)(void* self, const char* path);
    int (*number)(void* self, const char* key); const char* (*text)(void* self, const char* key); int (*setNumber)(void* self, const char* key, int value); int (*setText)(void* self, const char* key, const char* value);
    void* (*read)(void* self, const char* path, DWORD most, DWORD* size); void (*release)(void* self, void* bytes); int (*write)(void* self, const char* path, const void* bytes, DWORD size);
    int (*tab)(void* self); int (*decoder)(void* self, const JupiterDecoder* d); int (*films)(void* self, const JupiterFilms* f); const JupiterMf* mf; int (*speakers)(void* self);
} JupiterHost;

typedef struct JupiterInfo                                              // what JUPITER_PLUGIN fills in. Jupiter shows all of it, and refuses a plugin without a name, version, author or licence
{
    DWORD size, api; const char *name, *version, *author, *licence, *about, *built;   // version: numbers and dots, "1.2" or "1.2.3". licence: its short name, "MIT", "GPL-2.0-or-later"; the full text goes into the plugin's folder as LICENSE.txt. built: when, by the compiler
    bool (*start)(void); void (*stop)(void);
} JupiterInfo;

#ifdef __cplusplus
__declspec(selectany) const JupiterHost* jupiterHost = NULL;            // one for all source files of a plugin
namespace jupiter
{
#pragma warning(push)
#pragma warning(disable: 4505)                                          // what a plugin doesn't use is left out
#define JUPITER_FORMAT(text, cap) char text[cap]; { va_list va; va_start(va, format); _vsnprintf_s(text, cap, _TRUNCATE, format, va); va_end(va); }
// ---- in start(): what the plugin adds. False: refused, the log says why
static bool page(const JupiterPage& p) { return jupiterHost->page(jupiterHost->self, &p) != 0; }
static bool page(int place, const char* name, void (*fill)(JupiterView*, void*), int (*act)(const JupiterView*, const JupiterRow*, WORD, void*) = NULL, void* user = NULL) { JupiterPage p; memset(&p, 0, sizeof p); p.size = sizeof p; p.place = place; p.name = name; p.fill = fill; p.act = act; p.user = user; return page(p); }
static bool filePage(const char* extensions, const char* name, void (*fill)(JupiterView*, void*), int (*act)(const JupiterView*, const JupiterRow*, WORD, void*) = NULL, void* user = NULL) { JupiterPage p; memset(&p, 0, sizeof p); p.size = sizeof p; p.place = JUPITER_FILES; p.files = extensions; p.name = name; p.fill = fill; p.act = act; p.user = user; return page(p); }
static bool button(int place, const char* name, int (*act)(const JupiterView*, const JupiterRow*, WORD, void*), void* user = NULL) { return page(place, name, NULL, act, user); }
static bool setting_(int kind, const char* key, const char* name, int low, int high, int first, const char* const* choices, const char* text) { JupiterSetting s; memset(&s, 0, sizeof s); s.size = sizeof s; s.kind = kind; s.key = key; s.name = name; s.low = low; s.high = high; s.first = first; s.choices = choices; s.firstText = text; return jupiterHost->setting(jupiterHost->self, &s) != 0; }
static bool toggle(const char* key, const char* name, bool first) { return setting_(JUPITER_TOGGLE, key, name, 0, 1, first, NULL, NULL); }                      // settings: shown on the plugin's page, kept in its folder
static bool choice(const char* key, const char* name, const char* const* words, int count, int first) { return setting_(JUPITER_CHOICE, key, name, 0, count - 1, first, words, NULL); }
static bool range(const char* key, const char* name, int low, int high, int first) { return setting_(JUPITER_NUMBER, key, name, low, high, first, NULL, NULL); }
static bool textSetting(const char* key, const char* name, const char* first) { return setting_(JUPITER_TEXT, key, name, 0, 0, 0, NULL, first); }
static bool listen(void (*fn)(int event, int value, const char* text, void* user), void* user = NULL) { return jupiterHost->listen(jupiterHost->self, fn, user) != 0; }   // the events above
static bool idle(int (*fn)(void* user), void* user = NULL) { return jupiterHost->idle(jupiterHost->self, fn, user) != 0; }   // longer work in slices of 100 ms at most, called while nothing else waits. Return 0 when there is nothing to do for now
static bool decoder(const JupiterDecoder& d) { return jupiterHost->api >= 2 && jupiterHost->decoder(jupiterHost->self, &d) != 0; }                             // new formats for the music player
static bool films(const JupiterFilms& f) { return jupiterHost->api >= 4 && jupiterHost->films(jupiterHost->self, &f) != 0; }          // new kinds of films
static const JupiterMf* filmParts() { return jupiterHost->api >= 4 ? jupiterHost->mf : NULL; }
static int speakers() { return jupiterHost->api >= 4 ? jupiterHost->speakers(jupiterHost->self) : 2; }                              // (any thread) 6 when the console plays surround, otherwise 2
// ---- in fill()
static JupiterRow* add(JupiterView* v, const char* name, const char* format = "", ...) { JUPITER_FORMAT(t, 64) return jupiterHost->add(v, name, t); }
static JupiterRow* opens(JupiterView* v, WORD id, const char* name, const char* format = "", ...) { JUPITER_FORMAT(t, 64) JupiterRow* r = jupiterHost->add(v, name, t); r->id = id; r->flags = JUPITER_OPENS; return r; }
static void caption(JupiterView* v, const char* name) { jupiterHost->add(v, name, "")->flags = JUPITER_CAPTION; }
static void fail(JupiterView* v, const char* format, ...) { JUPITER_FORMAT(t, 160) v->failed = 1; v->count = 0; strcpy_s(v->note, t); }
static short image(ULONGLONG key, const void* bytes, DWORD size) { return jupiterHost->image(jupiterHost->self, key, bytes, size); }   // a small square picture for a row. The same key is the same picture: asking again is free, also with bytes = NULL
// ---- talking to the user
static void toast(const char* format, ...) { JUPITER_FORMAT(t, 128) jupiterHost->toast(jupiterHost->self, t); }                     // (any thread) one line for a few seconds
static bool ask(const char* text, const char* yes = "Yes", const char* no = "Cancel", bool hold = false) { return jupiterHost->ask(jupiterHost->self, text, yes, no, hold) != 0; }   // hold: A has to be held, for what cannot be undone
static bool progress(const char* text, float part = -1) { return jupiterHost->progress(jupiterHost->self, text, part) != 0; }   // 0 to 1, or -1. False: the user pressed B, stop. It goes away by itself after the callback
static bool keyboard(const char* title, const char* first, char* out, int cap) { return jupiterHost->keyboard(jupiterHost->self, title, first, out, cap) != 0; }
// ---- the rest
static void log(const char* format, ...) { JUPITER_FORMAT(t, 400) jupiterHost->log(jupiterHost->self, t); }                         // (any thread) debug output, with the plugin's name in front
static void refresh() { jupiterHost->refresh(jupiterHost->self); }                                                                    // (any thread) something changed: visible pages are filled again
static int number(const char* key) { return jupiterHost->number(jupiterHost->self, key); }                                            // a setting's value; toggle: 0 or 1, choice: from 0
static const char* text(const char* key) { return jupiterHost->text(jupiterHost->self, key); }                                        // good until the setting changes
static bool setNumber(const char* key, int value) { return jupiterHost->setNumber(jupiterHost->self, key, value) != 0; }
static bool setText(const char* key, const char* value) { return jupiterHost->setText(jupiterHost->self, key, value) != 0; }
static const char* folder() { return jupiterHost->folder; }                                                                           // the plugin's own folder with a "\" at the end, for its data
static void* read(const char* path, DWORD* size, DWORD most = 1 << 20) { return jupiterHost->read(jupiterHost->self, path, most, size); }   // a whole file with a 0 after it, or NULL (missing, larger than most). Give it back with release
static void release(void* bytes) { jupiterHost->release(jupiterHost->self, bytes); }
static bool write(const char* path, const void* bytes, DWORD size) { return jupiterHost->write(jupiterHost->self, path, bytes, size) != 0; }   // written beside the old file and then put in its place
static int launch(const char* path) { return jupiterHost->launch(jupiterHost->self, path); }                                          // starts a XEX; return what this returns from act()
static int visibleTab() { return jupiterHost->tab(jupiterHost->self); }                                                               // (any thread)
#pragma warning(pop)
}
// Once per plugin, at file level. After it: static bool start() and static void stop(). start() false = the plugin cannot run here
#define JUPITER_PLUGIN(name, version, author, licence, about) \
    typedef char Jupiter_name_version_author_and_licence_must_not_be_empty[sizeof(name) > 1 && sizeof(version) > 1 && sizeof(author) > 1 && sizeof(licence) > 1 ? 1 : -1]; \
    static bool start(); static void stop(); static bool jupiterStart(void) { return start(); } static void jupiterStop(void) { stop(); } \
    extern "C" const JupiterInfo* JupiterPluginEntry(const JupiterHost* host) { static const JupiterInfo info = { sizeof(JupiterInfo), JUPITER_API, name, version, author, licence, about, __DATE__ " " __TIME__, jupiterStart, jupiterStop }; if (host->api < JUPITER_API) return &info; jupiterHost = host; return &info; }
#endif
#endif
