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

## Music
`media_music.h` is the player the pages talk to. It uses the console's own (XMP) for lists of MP3 and WMA, and `media_decoded.h` as soon as a plugin's format is in the list. Tests: `TEST_DECODE` with `tests/decode.mjs` (is the sound right), `TEST_PLAYER` with six short songs in `testdata\music` (the controls).

## Films
XAV, the console's film player, gets its file readers and decoders from two functions, `XmfCreateMediaSource` and `XmfCreateDecoder`. `build.ps1` renames them in a copy of their object, so that XAV calls ours in `media_supply.h`: the originals answer first, then the plugins (`JupiterFilms`). That is all Jupiter knows about it; the rest is in `plugins/ffmpeg/films.cpp`. Test: films in `testdata\films`, `TEST_MEDIA,TEST_MEDIA_PLAY=1`; `TEST_SPEAKERS=6` acts as if the console were set to surround.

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
