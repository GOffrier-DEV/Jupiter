# Working on a module

One translation unit: `src/main.cpp` includes every module header. Each module is a namespace with the functions listed below; `main.cpp` calls them. Only edit files your module owns.

| Module | Files it owns | GPU budget (ms at 1280x720 2xMSAA) | Texture memory |
|---|---|---|---|
| planet maps | `tools/planets.mjs`, `media/planet0..4.bin` | - | 60 MB |
| planets | `src/planets.h`, `shaders/planet*.hlsl`, `tools/atmosphere.mjs`, `media/atmosphere.bin` | 5.0 (bodies 3, limb + clouds 2) | 4 MB |
| ships | `src/ships.h`, `shaders/surface.hlsl`, `shaders/ship*.hlsl`, `tools/ships.mjs`, `media/ship_*.bin` | 2.0 shadow map + 1.5 opaque + 0.3 glow | 6 MB |
| debris | `src/debris.h`, `shaders/debris*.hlsl`, `tools/debris.mjs`, `media/debris*.bin` | 1.2 | 16 MB |
| fx | `src/fx.h`, `shaders/fx*.hlsl`, `tools/fx.mjs`, `media/fx*.bin` | 1.5 worst frame | 16 MB |
| events | `src/events.h`, `shaders/event*.hlsl`, `tools/events.mjs`, `media/event*.bin` | 0.6 worst frame | 8 MB |
| sky | `src/sky.h`, `shaders/sky*.hlsl`, `tools/sky.mjs`, `media/sky*.bin` | 0.5 | 12 MB |
| post | `src/post.h`, `shaders/post*.hlsl`, `tools/grade.mjs`, `media/grade.bin` | 2.5 | 6 MB |
| hud, sound | `src/hud.h`, `src/sound.h`, `shaders/hud*.hlsl`, `tools/hud.mjs`, `tools/sound.mjs`, `media/hud*.bin`, `media/sound*` | 0.5 | 4 MB + 6 MB audio |

`load()` once at start; `update(f)` every frame before any rendering, no D3D calls except filling a `Stream`, no allocation; `draw(f)` opaque; `blend(f)` see-through; `ships::preScene(f)` off-screen passes before tiling. Everything between `BeginTiling` and `EndTiling` is recorded once and replayed for two tiles: no locks, no render-target changes, no resolves inside `draw`/`blend`.

## Fixed facts
- The finished picture is `outW` x `outH`: the resolution the console is set to, by the rule in `size.h` (all modes: `tests/size.cmd`). A file `size.txt` with `640x480` or `640x480w` (wide) next to `jupiter.xex` tries another one. Interface, films and pictures are drawn at that size in 1280x720 coordinates; the scene stays 1280x720 (`W`, `H`) and is scaled in the last pass of `post.h`.
- Start: from first instruction to first picture about 3.2 s after a real boot; `tests/start_read.mjs` reads the log of the last start from the console's memory. Starts over the debug connection are slower and prove nothing. What used to take 29 s was not Jupiter: with the console's automatic sign-in on, Dashlaunch's `lhelper.xex` calls `XamUserLogon(profile, 0x80004, NULL)` and waits for Xbox LIVE before it starts the default program. `src/profile_signin.h` makes the same call after the scene is up, on a thread of its own.
- While a film runs (`sys::resting`) all background work waits: long loops call `sys::rest()`.
- Positions reach shaders **camera relative** (`world - f.cam.pos`, computed on the CPU). `c0..c3` vertex = rows of clip matrix, `dot` each with `float4(rel,1)`. Pixel `c0` = direction to the sun, `c1` = sun colour. They are set before every `draw`/`blend`, your own constants start at vertex `c4` and pixel `c2`.
- Reversed infinite Z: far is 0, near is 1, test is GREATEREQUAL. Sky draws at clip z = 0.
- Output linear HDR to a 7e3 target (max 31.875, no negatives, no useful alpha). `blend` is premultiplied: `rgb + dst * (1 - a)`.
- State you may assume: `stateOpaque()` / `stateBlend()` in `src/frame.h`. Set anything else yourself, including every sampler state and vertex declaration you use.
- Shaders: first line `// build: vs ps ps_lit:EMISSIVE=1`. The build makes `<file><suffix>_<stage>.h` with `g_<file><suffix>_<stage>`, plus a `.txt` listing with cycle estimates.
- Textures: `loadTexture` in `src/assets.h`. File block = 4 big-endian dwords `kind, height<<16 | width (height 0 = square), levels, data byte count` then every mip, 16-bit byte-swapped DXT data. kind 0 colour DXT1 in the PWL gamma curve, 1 DXN normals, 2 DXT5A mask, 3 DXT5 linear, 4 DXT1 linear. `tools/bake.mjs` has the block encoders and the PWL curve.
- `kPlanets`, `kShots`, camera, jump timing and controls are locked. So is `scene.h`.

## Plugins
`src/plugins.h` loads them, `sdk/jupiter_plugin.h` is what they are written against. That interface only grows: new functions go to the end of `JupiterHost`, new fields to the end of a struct, and `JUPITER_API` goes up. Test: send `sdk/examples/Hello`, `sdk/examples/TextViewer` and `tests/BadPlugin` with `sdk/build-plugin.ps1`, run `tests/console.ps1 -Name pt -Define TEST_PLUGINS,TEST_TAB=1,TEST_PAD=W -Until 'PLUGINS done'`, and delete BadPlugin from the console again.

## Discord
`src/presence.h` loads `presence.xex` (sources in `../presence`) and tells it once a second what goes on, through `PresenceShared` in `presence/presence.h`. The module is a system module: it outlives every change of program, and a changed one is used only after a restart of the console. Raise `PRESENCE_VERSION` with every change of the shared structs. When Jupiter's beat stops, the module looks at the running title itself.
- `XexLoadImage` refuses a system module to a thread of the program (C0000022). A system thread does it.
- A system module cannot export functions without Microsoft's own tools, so Jupiter calls its entry point with `PRESENCE_CALL`. The entry point is at +0x3C of the kernel's entry for the module, checked on 17559.
- Discord doesn't check whether a picture exists. `lookup()` does.
- On the dashboard Discord shows the kind of console, the kernel version, the gamertag and Gold or Silver, read by `host::console()`. The page that is open is not shown.
- Title and picture go out in one update. While a part is on its way (`waits`) nothing is sent, for 8 s at most; the module loads each picture once through Discord's own picture server, which otherwise fetches it only when somebody first looks.
- The module's entry point is `DllMain`, so the C runtime is never set up: no `sprintf` family, no `malloc`, no global constructors. They work by luck in Xenia and bring the console down. `presence/build.ps1` refuses them; use `print()` in `plugin.cpp`.
- Never wait in `select()`: a program start takes the console's network down and up, and a `select()` waiting then never returns, whatever its time limit. Look with a time limit of 0 and sleep.
- The start is as short as the network allows. Jupiter loads the module right after the settings, and the module looks every 5 ms whether the console has an address; it doesn't wait for the sign-in to LIVE, which comes seconds later. What the last start learned is kept in `discord2.bin`, encrypted with the console's own key: the servers' addresses, the checked certificate, the TLS sessions and the orb's picture name. So the next start needs no name lookup and no second certificate check, and the first activity goes out as soon as Discord confirms the sign-in (inside the sign-in message Discord refuses it with 4000). Lines for `presence.log` are held in memory until then, for 15 s at most, because each one takes 30 ms on the disk.
- When the console turns off, the module says goodbye, so Discord clears at once and not when the connection times out. The kernel asks one function before it turns off (kernel 701, registered by xam: 0 = not yet), and xam uses that to fade out while the network still runs. The module stands in front of xam's function, notes the time and gives xam's own answer. Kernel 38 is too late: the other processors have stopped by then. A restart doesn't come this way, so Jupiter's own restart tells the module first (`presence::ending()`).
- `presence.log` in Jupiter's folder has every step of the module's start, for a crash.
- Tests: `presence/test.sh check` on a PC against the real servers, `presence/xenia.ps1` for the real module in Xenia, `TEST_DISCORD=1` on the console.

## Music
Songs from a server come from a plugin (`JupiterMusic`): `plugins.h` keeps the sources and opens a stream in steps that never wait, `media_files.h` merges the songs a source hands over into the library (a file on a drive wins over the same song on the server), `media_decoded.h` plays them and pauses while nothing has come, `media_cover.h` fetches the covers. The plugin is `plugins/navidrome`; `test/test.sh` there runs its core on a PC against a real server.

`media_music.h` is the player the pages talk to. It uses the console's own (XMP) for lists of MP3 and WMA, and `media_decoded.h` as soon as a plugin's format is in the list. Tests: `TEST_DECODE` with `tests/decode.mjs` (is the sound right), `TEST_PLAYER` with six short songs in `testdata\music` (the controls).

`media_guide.h` puts every song into the guide. Two things are needed. The guide shows a song, and lets its buttons work, only while the *user* controls the music and not the running program: so Jupiter hands control over as soon as something plays (`take`) and then speaks for the user, because the console takes no XMP orders from a program in that time. Always use its `pause`, `resume`, `skip`, `release`, `volume` and `behaviour`, never XMP directly. The console takes control back by itself when the music ends, and the user's own shuffle and repeat are put back. And decoded songs are unknown to the console: they get a companion, a playlist with the same names in the same order in which every entry is `silence.mp3` (20 minutes, written once next to jupiter.xex). `follow` keeps the two together, both ways. `-Define TEST_GUIDE` writes what the console answers to `guide.log`. Xenia has none of this: test on a console. The volume is linear, 0 to 20 steps of 5%, so that Jupiter and the guide show the same number. A title's playlist ends with the title, so no music goes on into a game yet.

## Films
`media_player.h` has two players behind one interface (`Player`, from `pick()`). `first` asks the plugins' film engine (`JupiterFilmEngine` in `sdk/jupiter_plugin.h`): the plugin then plays the whole film, picture and sound, and draws with Jupiter's Direct3D, lent through `sdk/jupiter_d3d.h`. What the engine refuses, at opening or later, goes to XAV from the same place without a message; the log says why. `http://` addresses go straight to XAV.

XAV, the console's film player, gets its file readers and decoders from two functions, `XmfCreateMediaSource` and `XmfCreateDecoder`. `build.ps1` renames them in a copy of their object, so that XAV calls ours in `media_supply.h`: the originals answer first, then the plugins (`JupiterFilms`). That is all Jupiter knows about it; the rest is in `plugins/ffmpeg/films.cpp`, and the engine in `engine.cpp` and `film_*.c` next to it. Test: films in `testdata\films`, `TEST_MEDIA,TEST_MEDIA_PLAY=1`; `TEST_SPEAKERS=6` acts as if the console were set to surround. The console's H.264 decoder needs a low priority queue on the device. It is made when a film of that player opens and removed when it closes (`xav::queue`), because `Swap` holds the GPU until the picture is on the screen for as long as such a queue exists, and the plugin's films then miss refreshes.

## Memory during a film
BACK in a film opens the list of sound tracks and subtitles (`tracks` in `media_view.h`), filled from `about()` of the plugin's film engine; the console's own player cannot switch tracks, and the list says so. `film_trial.h` writes `film.log`, what every film shows and costs, but only when a file `log.txt` or `play.txt` lies next to `jupiter.xex`; its first lines say how. Before each film it also writes what an earlier one may have left: the number of low priority queues, the console's decoder modules, the swap interval, free memory and the threads.

In a film nothing may clear, draw or resolve between `Swap` and `media::update`: the first drawing after `Swap` makes the GPU wait for the screen, and a plugin that decodes on the GPU needs that time.

`media_tracks.h` remembers the tracks chosen by hand, in `media.txt`: exactly for the last 256 films, and the languages for all others. The rule and its test: `tests/tracks.cpp`.

`film_memory.h` gives a film about 110 MB (measured at 1920x1080): every texture that came through `loadTexture`/`loadCube` and every render target made with `film_memory::target` is freed before a player opens and comes back after it closed. The scene fades out first (0.2 s, `media_view::leaving()`). Afterwards the interface is there at once, on black, and the scene is not drawn until every file is loaded; then a few pictures are drawn unseen, so that exposure and glow settle, and it fades in over 0.7 s. Nothing may appear later: do not load a part of the scene on the side. Make new textures and targets the same way and add a new file's name to `kParts`; a part whose file is missing, or for which there was no memory, stays away until after the next film (its bit in `film_memory::there` is off). Never keep an address inside a texture, only the texture object: its memory moves. Test: `build.ps1 -Out build\jupmem_t -Define TEST_FILM_MEMORY,TEST_FAKE`, start as `t_jupmem.xex` (9 rounds, under a minute); the report is `testdata\jupmem\report.txt`.

## Text
`text.h` and `letters.h` draw every line of text. Text is Latin-1 or UTF-8. Oxanium comes from `media/hud.bin`; letters it doesn't have are made while running, on a thread of their own, from the Noto fonts in `media/fonts`, into one texture of limited size. A letter no font has is an empty box, and `film.log` or the debug output names it once. Right-to-left text is put in order and Arabic letters are joined in a simple way; Thai and Devanagari are not shaped. Test on the PC: `tests/letters.cpp`.

## Hardware rules Xenia will not catch
- The scene (7e3) and final (10:10:10:2) targets blend only opaque or additive unless `D3DRS_HIGHPRECISIONBLENDENABLE` is on. `stateBlend()` turns it on (half fill rate); do the same for any blending of your own. Without it: hard alpha steps and wrong colours.
- Vertex, index and texture memory is write-combined. Never use `XMemCpy`, `XMemSet`, `__dcbz128`, `__lvlx/__stvlx` on it (compile error for the first two), never read it back. Use `XMemCpyStreaming_WriteCombined` or plain sequential writes.
- VMX loads and stores (`__lvx`, `__stvx`, XMVECTOR) need 16-byte alignment.
- No floating point or system calls in GPU/vblank callbacks.
- Never link `xbdm.lib`. Never invent an API: the SDK manual is unpacked as HTML, search it.
- No `clip()`/alpha test on large opaque surfaces: it disables early Z.

## Tests
- **Never kill `watch.exe`** (nor a script that runs it, nor with `timeout`): end it with `watch.exe stop`. The console keeps the subscription of a killed one and then waits up to 40 s for it at every start, module and message; only switching it off helps.
- `.\build.ps1 -Out build` must be clean (`/W3 /WX`).
- `.\tests\xenia.ps1 -Xenia <exe> -Adapter -2 -Only 0,1` builds with `TEST_TAB=n`, runs, saves `build/xenia/n.png`. `-Define X=1` adds your own test flags. Software rendering gives about 4 fps, so use it to judge the picture, never speed. Look at the picture at full size.
- The GPU cost is an **estimate** from the fxc listing (cycles per 64 pixels or vertices) until measured on the console.
