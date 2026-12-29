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
| [FFmpeg](https://ffmpeg.org) 9.0.2, only in the FFmpeg plugin | built unchanged by `plugins/ffmpeg/configure.sh`, not in this repository. Its exact source: [ffmpeg-9.0.2.tar.xz](https://ffmpeg.org/releases/ffmpeg-9.0.2.tar.xz), SHA-256 `8c3850283eb25fa026482078a04051e0be17347b09ef81a0849bec15a96e002e` | LGPL-2.1-or-later, used as GPL-2.0-or-later |
| [picolibc](https://github.com/picolibc/picolibc), only in the FFmpeg plugin | from RXDK-360, not in this repository | [BSD style licences](licenses/picolibc.txt) |
| [Oxanium](https://github.com/sevmeyer/oxanium) font | `xbox/media/hud.bin` and `mediafont.bin`, `examples/shared/fonts.css` | [SIL OFL 1.1](licenses/Oxanium-OFL.txt) |
| Saira Condensed font | `examples/shared/fonts.css` | [SIL OFL 1.1](licenses/SairaCondensed-OFL.txt) |
| NASA's Extravehicular Mobility Unit model | `examples/shared/suit.js`, and the suits in `xbox/media/debris_mesh.bin` and `event_crew.bin` | Public domain |
| Xbox, Xbox 360 and XNA logos, icons of the Xbox 360 dashboard | `xbox/media/logo_*.png` | Trademarks and artwork of Microsoft, not covered by this licence |

Jupiter is not made or endorsed by Microsoft.
