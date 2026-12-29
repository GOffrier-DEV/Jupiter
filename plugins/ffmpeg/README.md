# FFmpeg plugin

Gives Jupiter's music and film players the audio decoders of [FFmpeg](https://ffmpeg.org) 9.0.2: 211 of them, every one FFmpeg brings itself. That includes AAC, ALAC, Vorbis, Opus, Speex,
FLAC, WavPack, Monkey's Audio, Musepack, TAK, TTA, AC-3, E-AC-3, DTS, TrueHD, DSD, AMR, ATRAC and the formats of many games. The songs appear under Media > Music and play like all
others, one after the other without a gap. [All of them in a table](../../docs/CODECS.md). Tags aren't needed: without them a song is listed by its file name.

## Install

Copy the folder `FFmpeg` into `plugins` next to `jupiter.xex`. It takes 7.5 MB of memory while it's on.

## Limits

- The music stops when Jupiter is left. Lists with nothing but MP3 and WMA use the console's own player, which goes on in games.
- Surround goes out as 5.1 when the console is set to Dolby Digital or WMA Pro. Otherwise it is mixed to stereo, with the values the studio put into the file where there are any.
- DST, the compressed form of Super Audio CDs, decodes only just as fast as it plays, so it may stutter.
- Films play in the console's own player, which also decodes the pictures. The plugin adds what it lacks: files it cannot open, such as MKV, and sound it cannot decode, such as AAC. So the picture has to be one the console knows: H.264 or MPEG-4 in MKV and the like. HEVC, VP9 and AV1 don't play.
- In files the plugin reads, films go faster forwards but not backwards.

## How it's built

`build.ps1` does everything. It needs the Xbox 360 SDK, RXDK-360, Python 3, and once WSL with gcc, make and python3.

- `configure.sh` downloads FFmpeg's official source, checks its hash and builds it unchanged with RXDK's clang
- `wrap.c` is what FFmpeg meets: files come from Jupiter, which reads them with the console's own functions, and what FFmpeg wants from an operating system is answered here
- `elf2coff.py` turns clang's objects into ones the SDK's linker takes
- `check.py` looks for two faults of the compiler: a stack that is restored wrongly, and 64 bit results used as comparisons, which the console sees only half of
- `FFmpeg.cpp` is the plugin and the music, `films.cpp` the reader and the sound decoder for the film player, `mf.h` the parts of Media Foundation they need

## Is the sound right?

`xbox/tests/decode.mjs` decodes files on the console and measures the result against FFmpeg on a PC. With 218 files of 123 codecs, most of them from FFmpeg's own tests, all codecs came
out the same (60 dB or better). The decoders for which there was no file haven't been heard yet.

## Licence

The plugin is GPL-2.0-or-later. FFmpeg is LGPL-2.1-or-later, and used here as GPL-2.0-or-later (`--enable-gpl`). [picolibc](https://github.com/picolibc/picolibc) is under BSD
style licences. The method and `elf2coff.py` come from [NXEfix](https://github.com/GOffrier-DEV/NXEFix).
