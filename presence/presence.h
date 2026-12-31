// What Jupiter and presence.xex tell each other. presence.xex is a system module of its own: it stays in memory while games run and talks to Discord by itself.
// Jupiter gets the one Shared by calling the module's entry point with PRESENCE_CALL and a PresenceCall, writes what is going on into "state" and beats once a second.
// Without a beat for BEAT_LOST ms the module looks at the running title itself.
#pragma once
enum { PRESENCE_VERSION = 2, PRESENCE_BEAT_LOST = 5000 };
enum { PRESENCE_NOTHING, PRESENCE_DASHBOARD, PRESENCE_MUSIC, PRESENCE_FILM, PRESENCE_GAME };                 // GAME: written just before another program is started
enum { PRESENCE_LINK = 1, PRESENCE_UNLINK, PRESENCE_CANCEL };                                                // orders
enum { PRESENCE_UNLINKED, PRESENCE_ASKING, PRESENCE_CODE, PRESENCE_CONNECTING, PRESENCE_ONLINE, PRESENCE_WAITING, PRESENCE_OFF };   // CODE: code and link are to be shown; WAITING: no connection, tries again
enum { PRESENCE_SHOW_MUSIC = 1, PRESENCE_SHOW_FILMS = 2, PRESENCE_SHOW_GAMES = 4, PRESENCE_SHOW_COVERS = 8 };                          // what may be shown; COVERS: look the album's cover up online
typedef struct PresenceState                                                                                 // texts are UTF-8
{
    unsigned kind, title, paused, at, length;                                                                // title: title ID, 0 = none. at, length: ms
    char name[260], line[260], extra[260];                                                                   // music: title, artist, album. Film: file name, what it is, -. Game: name, -, -. Dashboard: page, -, -
    unsigned soon; char release[40], isrc[16];                                                               // music, for its cover: MusicBrainz' number of the release and the recording's own number, "" = not known. soon: they are still being looked for
} PresenceState;
typedef struct PresenceShared
{
    unsigned version, size;
    volatile long turn, beat, on, show, order;                                                               // turn: odd while state or next is being written. beat: counts up. on: 0 = nothing is shown and nothing is sent
    PresenceState state, next;                                                                               // next: the song that comes after this one, so that its cover is ready when it starts; kind PRESENCE_NOTHING = not known
    volatile long status, change;                                                                            // from here on written by the module; change counts up
    char code[16], link[96], account[96], problem[128], shown[260];                                          // shown: what Discord was told last
} PresenceShared;
enum { PRESENCE_CALL = 0x4A505243 };                                                                         // "JPRC"
typedef struct PresenceCall { unsigned version; const char* where; PresenceShared* shared; const char* log; } PresenceCall;   // where: Jupiter's folder, "\\Device\\..."
