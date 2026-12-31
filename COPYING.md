# Licences

Jupiter is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free
Software Foundation, either version 2 of the License, or (at your option) any later version (**GPL-2.0-or-later**, see [LICENSE](LICENSE)).
It comes without any warranty. Copyright 2026 GOffrier-DEV.

Additional permission: you may link Jupiter with the libraries of Microsoft's Xbox 360 SDK and pass on the result. The licence doesn't cover those
libraries themselves.

## Parts from elsewhere

| Part | Where | Licence |
|---|---|---|
| [NXEfix](https://github.com/GOffrier-DEV/NXEFix) | `xbox/src/homebrew_ftp.h`, `games_crypt.h`, `games_lzx.h`, `games_xbe.h`, `media_tags.h`, `plugins/ffmpeg/elf2coff.py`, part of `package_sign.h` | GPL-2.0-or-later |
| [FFmpeg](https://ffmpeg.org) 9.0.2, only in the FFmpeg plugin | built by `plugins/ffmpeg/configure.sh` with our changes: `plugins/ffmpeg/own/ffmpeg.patch` for its files, and the files in `plugins/ffmpeg/own` that are added, some of them made from FFmpeg's. The film engine (`film_head.c`, `film_tail.c`, `film_options.c`, `film_core.py`) is made from its `ffplay.c`, Copyright 2003 Fabrice Bellard. FFmpeg itself is not in this repository. The exact source the changes belong to: [ffmpeg-9.0.2.tar.xz](https://ffmpeg.org/releases/ffmpeg-9.0.2.tar.xz), SHA-256 `8c3850283eb25fa026482078a04051e0be17347b09ef81a0849bec15a96e002e` | LGPL-2.1-or-later, used as GPL-2.0-or-later |
| [picolibc](https://github.com/picolibc/picolibc), only in the FFmpeg plugin | from RXDK-360, not in this repository | [BSD style licences](licenses/picolibc.txt) |
| [libass](https://github.com/libass/libass) 0.17.5, only in the FFmpeg plugin | built by `plugins/ffmpeg/subs/libs.sh`, unchanged | [ISC](licenses/libass.txt) |
| [FreeType](https://freetype.org) 2.15.0, only in the FFmpeg plugin | same | GPL-2.0-or-later, one of the two licences FreeType offers (its own, the FTL, doesn't go with GPL 2) |
| [FriBidi](https://github.com/fribidi/fribidi) 1.0.18, only in the FFmpeg plugin | same | [LGPL-2.1-or-later](licenses/FriBidi.txt) |
| [HarfBuzz](https://github.com/harfbuzz/harfbuzz) 15.2.0, only in the FFmpeg plugin | same | [MIT, the old style](licenses/HarfBuzz.txt) |
| [libunibreak](https://github.com/adah1972/libunibreak) 8.0.1, only in the FFmpeg plugin | same | [zlib](licenses/libunibreak.txt) |
| [XUIHelper](https://github.com/SGCSam/XUIHelper) at commit c0d0830, only to make the Blades files | fetched and built by `guide/convert/convert.mjs`; our changes to it are `guide/convert/xuihelper.patch` | GPL-3.0, the patch too. It is a separate program and not part of Jupiter |
| [BearSSL](https://bearssl.org) at commit 7bea48e, in `presence.xex` and the Navidrome plugin | fetched by `presence/fetch.mjs`, unchanged | [MIT](licenses/BearSSL.txt) |
| [Oxanium](https://github.com/sevmeyer/oxanium) font | `xbox/media/hud.bin`, `examples/shared/fonts.css` | [SIL OFL 1.1](licenses/Oxanium-OFL.txt) |
| Saira Condensed font | `examples/shared/fonts.css` | [SIL OFL 1.1](licenses/SairaCondensed-OFL.txt) |
| [Noto](https://github.com/notofonts) fonts: Sans 2.015, Arabic 2.013, Hebrew 3.001, Thai 2.002, Devanagari 2.007, CJK 2.004 | `xbox/media/fonts`, unchanged, for letters Oxanium doesn't have | SIL OFL 1.1, the `*-OFL.txt` beside each font |
| [stb_truetype](https://github.com/nothings/stb) 1.28 by Sean Barrett | `xbox/src/stb_truetype.h`, altered: it reads the font file in pieces | Public domain or MIT |
| NASA's Extravehicular Mobility Unit model | `examples/shared/suit.js`, and the suits in `xbox/media/debris_mesh.bin` and `event_crew.bin` | Public domain |
| Xbox, Xbox 360 and XNA logos, icons of the Xbox 360 dashboard | `xbox/media/logo_*.png`, `assets/discord` | Trademarks and artwork of Microsoft, not covered by this licence |

Jupiter is not made or endorsed by Microsoft.
