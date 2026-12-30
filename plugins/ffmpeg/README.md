# FFmpeg plugin

Gives Jupiter's music and film players the audio decoders of [FFmpeg](https://ffmpeg.org) 9.0.2: 211 of them, every one FFmpeg brings itself. That includes AAC, ALAC, Vorbis, Opus, Speex,
FLAC, WavPack, Monkey's Audio, Musepack, TAK, TTA, AC-3, E-AC-3, DTS, TrueHD, DSD, AMR, ATRAC and the formats of many games. The songs appear under Media > Music and play like all
others, one after the other without a gap. [All of them in a table](../../docs/CODECS.md). Tags aren't needed: without them a song is listed by its file name.

## Install

Copy the folder `FFmpeg` into `plugins` next to `jupiter.xex`. It takes about 19 MB of memory while it's on, and much more while its film engine plays.

## Limits

- The music stops when Jupiter is left. Lists with nothing but MP3 and WMA use the console's own player, which goes on in games.
- Surround goes out as 5.1 when the console is set to Dolby Digital or WMA Pro. Otherwise it is mixed to stereo, with the values the studio put into the file where there are any.
- DST, the compressed form of Super Audio CDs, decodes only just as fast as it plays, so it may stutter.
- HEVC, VP9 and AV1 don't play. See below for what does.

## Films

The plugin has its own film engine, with picture decoders made for the console's processor and graphics chip. It plays:

- H.264 with 4:2:0 on the graphics chip: progressive with 8 or 10 bits, and interlaced with 8 bits. Interlaced films of the MBAFF kind only up to 720 x 576, larger ones are too slow
- VC-1 and WMV 9: progressive above 1280 x 720 on the graphics chip, smaller ones and interlaced VC-1 on the processor
- Pictures up to 4096 x 4096. H.264 larger than the graphics chip can take (8191 macroblocks, about 1080p) is decoded on the processor, 8 bit only and too slow for smooth playback: 1440p leaves out pictures, 4K soon shows only key pictures
- MPEG-1, MPEG-2, WMV 7 and 8 on the processor

Subtitles inside the file (text, and the pictures of DVDs and Blu-rays) and a choice of sound track belong to it. [What has been checked](../../docs/CODECS.md) is in the table. Text subtitles are drawn by libass with the styles and fonts they bring along; for other letters the fonts in Jupiter's `media\fonts` are used. If that fails, or memory is short, they appear as plain lines.

Interlaced films are taken apart into their fields, and the graphics chip makes the missing lines with FFmpeg's bwdif filter, so 25 or 30 pictures a second become 50 or 60. The decoded picture decides, not the
file, and progressive pictures stay as they are. "Interlaced films: smooth every field" in the settings switches it off.

Everything else goes to the console's own player without a message: MPEG-4, the kinds of H.264 not named above, and any film the engine gives up. 10 bit films with more than 30 pictures a second are tried, but may be too slow. For the console's player the plugin then only opens the file and decodes
the sound where the console cannot. In those films, files the plugin reads go faster forwards but not backwards.

"Films with FFmpeg's picture decoders" in the plugin's settings switches the engine off; "Subtitles in films" sets when they are shown. The engine needs Jupiter to free most of its own memory during a film.

Planned for later: HEVC, AV1, 1080i H.264 with MBAFF, and subtitles in separate .srt files.

## How it's built

`build.ps1` does everything. It needs the Xbox 360 SDK, RXDK-360, Python 3, Node, and WSL with gcc, make, git and python3. The first time takes about ten minutes.

- `configure.sh` downloads FFmpeg's official source, checks its hash, puts our decoders in with `apply.py` and builds it with RXDK's clang
- `subs/libs.sh` downloads libass, FreeType, FriBidi, HarfBuzz and libunibreak, checks their hashes and builds them unchanged
- `own/` holds those decoders: `ffmpeg.patch` for FFmpeg's own files, `new/` the files added to it, `xenon/` the parts for the processor, `gpu/` the parts that run on the graphics chip. They were developed outside this repository and are copied in as a whole, so changes made here get lost. `tools/` holds the scripts that wrote `xenon/m2/mb_kernels.h` and `gpu/shaders/intra_modes.hlsl`; the build doesn't need them
- `film_core.py` takes the clock and queue functions out of FFmpeg's `ffplay.c`; with `film_head.c`, `film_options.c` and `film_tail.c` they become the film engine. `engine.cpp` is its side towards the console: threads, sound, drawing (`film.hlsl`)
- `lace.cpp` runs the deinterlacer. `bwdif_core.hlsl` is the arithmetic of FFmpeg's `vf_bwdif.c`, rewritten for shaders and under the same LGPL-2.1-or-later; `bwdif.hlsl` fetches the lines and writes the made ones into memory
- `guard.cpp` is meant to catch a fault inside FFmpeg, so that a damaged file ends the film and not the console. After one the plugin opens nothing new until Jupiter is started again, because the stopped thread may have held locks; films then go to the console's player
- `sdk/jupiter_d3d.h` lends the plugin Jupiter's Direct3D, because a second copy inside the plugin cannot share the device
- `wrap.c` is what FFmpeg meets: files come from Jupiter, which reads them with the console's own functions, and what FFmpeg wants from an operating system is answered here
- `elf2coff.py` turns clang's objects into ones the SDK's linker takes
- `check.py` looks for two faults of the compiler: a stack that is restored wrongly, and 64 bit results used as comparisons, which the console sees only half of
- `FFmpeg.cpp` is the plugin and the music, `films.cpp` the reader and the sound decoder for the film player, `mf.h` the parts of Media Foundation they need

## Is the sound right?

`xbox/tests/decode.mjs` decodes files on the console and measures the result against FFmpeg on a PC. With 218 files of 123 codecs, most of them from FFmpeg's own tests, all codecs came
out the same (60 dB or better). The decoders for which there was no file haven't been heard yet.

## Patents

Video formats such as H.264 may be covered by patents in some countries. This project has no licences for them and gives none. `build.ps1 -WithoutFastFilter` leaves out the loop filter that works
on the whole picture at once (`own/gpu/fast`). The pictures are meant to be the same, but 1080p then only reaches about 30 of them a second.

## Licence

The plugin is GPL-2.0-or-later. FFmpeg is LGPL-2.1-or-later, and used here as GPL-2.0-or-later (`--enable-gpl`). [picolibc](https://github.com/picolibc/picolibc) is under BSD
style licences. The method and `elf2coff.py` come from [NXEfix](https://github.com/GOffrier-DEV/NXEFix).
