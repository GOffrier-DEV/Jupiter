# What Jupiter plays

Two things decode: the **console** itself, and the **FFmpeg plugin**, which has its own film engine and adds what the console lacks. The plugin is optional; without it only the console's column applies.

"Checked" means tried on a console, not just expected to work. An empty field means nobody has tried it yet.

## Films: picture

A film is first offered to the plugin's film engine, which decodes picture and sound itself. What the engine refuses goes to the console's own player without a message; there the plugin can still open the file and decode the sound. If that player cannot show it either, Jupiter says that the format isn't supported. Films from a media server always go to the console's player.

| Picture format | Plugin's film engine | Console's player | Checked: engine | Checked: console's player |
|---|---|---|---|---|
| H.264 / AVC, 8 bit, 4:2:0, progressive | yes | MP4, M4V, MOV; with the plugin MKV, TS, AVI and others | yes: MKV, MP4 | yes: MP4, MOV, MKV, TS |
| H.264, 8 bit, interlaced as separate fields (PAFF) | yes, up to 1920 x 1080 | not known | yes: MKV | |
| H.264, 8 bit, interlaced with MBAFF | up to 720 x 576; larger ones are refused, too slow | not known | yes: 720 x 576 in MKV; 1280 x 720 and 1920 x 1080 refused as expected | |
| H.264, 10 bit, 4:2:0, progressive | yes; may be too slow above 30 pictures per second | no | yes: 640 x 360 in MKV | |
| H.264, 10 bit interlaced, 4:2:2 or 4:4:4 | refused | no | | |
| MPEG-2, 4:2:0 and 4:2:2, progressive and interlaced | yes | MPG, MPEG, VOB | yes: MPG, MKV, interlaced too; 4:2:2: the decoder alone | yes: MPG |
| MPEG-1 | yes | no | | |
| WMV 9, VC-1 (WMV3, WVC1, WMVA), progressive | yes; above 1280 x 720 on the graphics chip | WMV, ASF | yes: MKV; on the graphics chip only the first film after a start, later ones on a PC only | yes: WMV |
| VC-1, interlaced | yes, on the processor | not known | yes: MKV | |
| WMV 7 | yes | WMV, ASF | yes: MKV | |
| WMV 8 | yes | WMV, ASF | the decoder alone | |
| MPEG-4 Part 2 (DivX 5 and newer, Xvid) | refused | AVI, MP4, M4V, MOV; with the plugin MKV and others | | yes: AVI, MP4 |
| H.265 / HEVC, VP8, VP9, AV1, Theora, Motion JPEG, ProRes, DivX 3 and all others | refused | no | | they don't play |

The engine opens every container the plugin reads. It was checked on a console in a test program that loads the finished plugin. "The decoder alone" means that only the picture decoder ran there, without a container, sound or screen.

The graphics chip does most of the work for H.264, and for progressive VC-1 and WMV 9 above 1280 x 720. MPEG-1, MPEG-2, WMV 7, WMV 8 and interlaced VC-1 are decoded on the processor.

Interlaced films become smooth by themselves in the engine: the graphics chip makes the missing lines with FFmpeg's bwdif filter, and 25 or 30 pictures per second become 50 or 60. Progressive pictures stay as they are. The plugin's settings can switch it off.

Jupiter lists files ending in `wmv asf mp4 m4v mov avi divx xvid mkv mpg mpeg ts vob`. A file can't be larger than 4 GB, because the console's file system can't hold a larger one.

| | Plugin's film engine | Console's player |
|---|---|---|
| Subtitles | inside the file: text, ASS with its styles, positions and fonts, DVD and Blu-ray pictures. Separate files such as .srt: no | no |
| Sound track | can be chosen | the one FFmpeg considers best |
| Faster forwards and backwards | both | both; only forwards in files the plugin opens |
| Chapters | no | no |

### Not in 1.4, planned for later

HEVC, AV1, H.264 with MBAFF in 1080i, and subtitles in separate .srt files.

### How fast the engine is

Measured on a console at 1920 x 1080, on a screen with 60 refreshes per second:

| Film | Result |
|---|---|
| H.264 High, 60 pictures per second, 20 Mbit/s | 59 per second over 3 seconds, none dropped |
| MPEG-2, 60 pictures per second, 40 and 80 Mbit/s | all 1680 pictures shown, in an earlier test player |
| VC-1, 24 pictures per second, 20 to 24 Mbit/s | none dropped, in an earlier test player |
| WMV 7, 60 pictures per second, 20 Mbit/s | too slow: about 36 per second |

A plugin built with `-WithoutFastFilter` reaches only about 30 pictures per second with H.264 at 1080p.

### Pictures larger than 1920 x 1080

Since 1.4, the engine takes pictures up to 4096 x 4096. The screen still shows 1080p at most, so a 1080p copy looks the same and plays better.

| Film | What decodes it | Measured on a console |
|---|---|---|
| H.264, 8 bit, up to 8191 macroblocks, such as 1080 x 1920, 800 x 2400 or 1440 x 1440 | graphics chip | all 24 pictures per second |
| H.264, 8 bit, 2560 x 1440, 24 pictures per second, 9 Mbit/s | processor | 11 per second, up to 0.5 s behind the sound |
| H.264, 8 bit, 4096 x 2160, 24 pictures per second, 80 Mbit/s | processor | about 9 per second at the start, then only key pictures, here one per second, in step with the sound |
| MPEG-2, 2560 x 1440 and 3840 x 2160, 24 pictures per second | processor | all of them |
| WMV 8, 2560 x 1440 | processor | 17 per second |

Still refused: more than 4096 on a side, and 10 bit H.264 that is too large for the graphics chip.

## H.264: the limits of the console's player

These limits hold without the plugin, for films from a media server and for what the engine refuses. The console's H.264 decoder is a Microsoft system module, `dash.ExtraAVCodecs.xex`, used through the Media Foundation film player in the Xbox 360 SDK. It is **not** the Windows decoder of the same family, and the limits differ a lot:

| | Xbox 360 decoder (the console's player) | Windows Media Foundation decoder, for comparison |
|---|---|---|
| Profiles | Baseline, Main, High [1][2] | Baseline, Main, High [3] |
| Highest level | **4.1** [1][2] | 5.1 [3] |
| Largest picture | **1920 x 1080**, coded as 1920 x 1088. The decoder's own upper bound is 2048 x 1088 [2] | 4096 x 2304, on Windows 7 1920 x 1088 [3] |
| Smallest picture | not documented | 48 x 48 [3] |
| Speed | made for **1080p at 30** or 720p at 60 frames per second. 1080p at 60 reaches only about 48 to 54, so it drops pictures [2] | depends on the PC |
| Bit rate | Microsoft tested up to **10 Mbit/s** at 1080p30. Nothing is blocked above that, but it "may be less than optimal" [1] | not stated [3] |
| Colour | 8 bit, 4:2:0 only. The decoder puts out 8 bit planes; 10 bit doesn't work [2] | 4:2:0 or monochrome [3] |
| High 10, High 4:2:2, High 4:4:4 | no | no, not listed [3] |
| Interlaced | not checked with Jupiter; Microsoft's FAQ doesn't mention it for H.264 | yes [3] |
| Sound next to it | Dolby Digital; everything else needs the plugin, 5.1 too | separate decoder |
| Graphics chip | does most of the work: transforms, prediction, motion compensation, deblocking. The processor does the entropy decoding [2] | DXVA 2 where there is one [3] |

What this means for your files in the console's player:

- **Plays well:** 1080p at 23.976, 24, 25 or 30 frames per second, 720p up to 60, High profile level 4.1 or lower, 8 bit. Checked with a 1920 x 1080 film at 24 frames per second and 9.7 Mbit/s: no picture dropped, no refresh missed.
- **Stutters:** 1080p at 50 or 60 frames per second. The plugin's engine is faster, see above.
- **Doesn't play:** 10 bit ("Hi10P", common for anime; the plugin's engine plays it), 4:2:2, 4:4:4, and anything larger than 1080p, 4K included.

A level written into a file is only a label. A file marked 5.1 may still play if its size and speed stay inside the limits above, but that hasn't been checked.

To make a file fit: `ffmpeg -i in.mkv -c:v libx264 -profile:v high -level 4.1 -pix_fmt yuv420p -vf "scale='min(1920,iw)':-2,fps=30" -maxrate 10M -bufsize 20M -c:a aac out.mp4`

### Other picture formats in the console's player

| Format | What Microsoft tested on the Xbox 360 [1] |
|---|---|
| MPEG-4 Part 2 | Simple and Advanced Simple Profile, 5 Mbit/s at 1280 x 720 and 30 frames per second. B-frames, interlacing, quarter pixel, global motion compensation and MPEG quantisation work. Nothing older than DivX 5 |
| WMV 7, 8, 9 and VC-1 | Simple, Main, and Advanced up to level 3; 15 Mbit/s at 1920 x 1080 and 30 frames per second |

Sources: [1] Microsoft's Xbox team, [December 2007 Video Playback FAQ](https://learn.microsoft.com/en-us/archive/blogs/xboxteam/december-2007-video-playback-faq). It describes what was tested then; the console blocks nothing above it. [2] [Xbox360-GPU-Video-Decoding](https://github.com/HG-ERIK/Xbox360-GPU-Video-Decoding), which took the decoder apart and measured it on a console. [3] Microsoft, [H.264 Video Decoder](https://learn.microsoft.com/en-us/windows/win32/medfound/h-264-video-decoder), for Windows only.

## Films: sound

| Sound | Console | With the plugin | Checked in films |
|---|---|---|---|
| AAC-LC, 2 channels | no. The stock dashboard plays it [1], the SDK's player refused it | yes | yes |
| AAC with more channels | no | yes | yes, 6 channels |
| HE-AAC | no | expected | |
| Dolby Digital (AC-3) | in AVI and MP4 | in every container | yes: AVI, MP4, TS |
| MP3 | in AVI | in MP4, MOV and MKV too | yes: AVI, MP4 |
| WMA 7, 8, 9, Professional, Lossless | in WMV [1] | | yes: WMA 9 |
| Dolby Digital Plus, DTS, TrueHD, Opus, Vorbis, FLAC, ALAC, PCM and the rest of the list below | no | expected | |

Surround goes out as 5.1 when the console is set to Dolby Digital or WMA Pro; otherwise the plugin mixes it down to stereo.

## Music

| Format | Console alone | With the plugin |
|---|---|---|
| MP3, WMA | yes, and it goes on in games | the same |
| WAV, FLAC, Opus | only with the NXEfix plugin | yes |
| everything below | no | yes |

Sampling rates are converted to 48000 Hz and the output is 16 bit. Files protected with DRM don't play.

## Pictures

JPEG (progressive ones too), PNG and BMP.

## All 211 sound decoders of the FFmpeg plugin

FFmpeg 9.0.2 with every sound decoder it brings itself. "Checked" (`yes` for 123 of 211): a file in this format was decoded on the console and matched FFmpeg on a PC to 60 dB or better. The others are built in, but no sample file was at hand.

### Lossy music and film sound (46)

| Format | FFmpeg's name | Checked |
|---|---|---|
| AAC (Advanced Audio Coding) | `aac` | yes |
| AAC LATM (Advanced Audio Coding LATM syntax) | `aac_latm` | yes |
| ADU (Application Data Unit) MP3 (MPEG audio layer 3) | `mp3adufloat` |  |
| aptX (Audio Processing Technology for Bluetooth) | `aptx` | yes |
| aptX HD (Audio Processing Technology for Bluetooth) | `aptx_hd` |  |
| ATRAC1 (Adaptive TRansform Acoustic Coding) | `atrac1` | yes |
| ATRAC3 (Adaptive TRansform Acoustic Coding 3) | `atrac3` | yes |
| ATRAC3+ (Adaptive TRansform Acoustic Coding 3+) | `atrac3p` | yes |
| ATRAC9 (Adaptive TRansform Acoustic Coding 9) | `atrac9` |  |
| ATSC A/52A (AC-3) | `ac3` | yes |
| ATSC A/52B (AC-3, E-AC-3) | `eac3` | yes |
| Bink Audio (DCT) | `binkaudio_dct` | yes |
| Bink Audio (RDFT) | `binkaudio_rdft` | yes |
| Cook / Cooker / Gecko (RealAudio G2) | `cook` | yes |
| CRI AHX | `ahx` |  |
| CRI HCA | `hca` |  |
| DCA (DTS Coherent Acoustics) | `dca` | yes |
| Dolby E | `dolby_e` | yes |
| FTR Voice | `ftr` |  |
| IAC (Indeo Audio Coder) | `iac` |  |
| IMC (Intel Music Coder) | `imc` | yes |
| Marian's A-pac audio | `apac` |  |
| MP1 (MPEG audio layer 1) | `mp1float` |  |
| MP2 (MPEG audio layer 2) | `mp2float` | yes |
| MP3 (MPEG audio layer 3) | `mp3float` | yes |
| MP3onMP4 | `mp3on4float` |  |
| MSN Siren | `msnsiren` | yes |
| Musepack SV7 | `mpc7` | yes |
| Musepack SV8 | `mpc8` | yes |
| Nellymoser Asao | `nellymoser` | yes |
| On2 Audio for Video Codec | `on2avc` |  |
| Opus | `opus` | yes |
| QDesign Music Codec 1 | `qdmc` |  |
| QDesign Music Codec 2 | `qdm2` |  |
| SBC (low-complexity subband codec) | `sbc` | yes |
| Siren | `siren` |  |
| Smacker audio | `smackaud` | yes |
| Ulead DV Audio | `dvaudio` |  |
| Vorbis | `vorbis` | yes |
| Voxware MetaSound | `metasound` |  |
| VQF TwinVQ | `twinvq` |  |
| Windows Media Audio 1 | `wmav1` | yes |
| Windows Media Audio 2 | `wmav2` | yes |
| Windows Media Audio 9 Professional | `wmapro` | yes |
| Xbox Media Audio 1 | `xma1` |  |
| Xbox Media Audio 2 | `xma2` |  |

### Lossless (17)

| Format | FFmpeg's name | Checked |
|---|---|---|
| ALAC (Apple Lossless Audio Codec) | `alac` | yes |
| ATRAC3 AL (Adaptive TRansform Acoustic Coding 3 Advanced Lossless) | `atrac3al` |  |
| ATRAC3+ AL (Adaptive TRansform Acoustic Coding 3+ Advanced Lossless) | `atrac3pal` |  |
| Bonk audio | `bonk` |  |
| FLAC (Free Lossless Audio Codec) | `flac` | yes |
| MLP (Meridian Lossless Packing) | `mlp` | yes |
| Monkey's Audio | `ape` | yes |
| MPEG-4 Audio Lossless Coding (ALS) | `als` | yes |
| OSQ (Original Sound Quality) | `osq` | yes |
| RealAudio Lossless | `ralf` | yes |
| RKA (RK Audio) | `rka` | yes |
| Shorten | `shorten` | yes |
| TAK (Tom's lossless Audio Kompressor) | `tak` | yes |
| TrueHD | `truehd` | yes |
| TTA (True Audio) | `tta` | yes |
| WavPack | `wavpack` | yes |
| Windows Media Audio Lossless | `wmalossless` | yes |

### DSD (Super Audio CD) (5)

| Format | FFmpeg's name | Checked |
|---|---|---|
| DSD, least significant bit first | `dsd_lsbf` |  |
| DSD, least significant bit first, planar | `dsd_lsbf_planar` |  |
| DSD, most significant bit first | `dsd_msbf` |  |
| DSD, most significant bit first, planar | `dsd_msbf_planar` |  |
| DST (Digital Stream Transfer) | `dst` | yes |

### Speech and telephony (20)

| Format | FFmpeg's name | Checked |
|---|---|---|
| AMR-NB (Adaptive Multi-Rate NarrowBand) | `amrnb` | yes |
| AMR-WB (Adaptive Multi-Rate WideBand) | `amrwb` | yes |
| Digital Speech Standard - Standard Play mode (DSS SP) | `dss_sp` | yes |
| DSP Group TrueSpeech | `truespeech` | yes |
| EVRC (Enhanced Variable Rate Codec) | `evrc` |  |
| G.723.1 | `g723_1` | yes |
| G.728) | `g728` | yes |
| G.729 | `g729` |  |
| GSM | `gsm` | yes |
| GSM Microsoft variant | `gsm_ms` | yes |
| iLBC (Internet Low Bitrate Codec) | `ilbc` |  |
| Micronas SC-4 Audio | `misc4` |  |
| QCELP / PureVoice | `qcelp` | yes |
| RealAudio 1.0 (14.4K) | `ra_144` | yes |
| RealAudio 2.0 (28.8K) | `ra_288` | yes |
| RealAudio SIPR / ACELP.NET | `sipr` | yes |
| RFC 3389 comfort noise generator | `comfortnoise` |  |
| Sipro ACELP.KELVIN | `acelp_kelvin` |  |
| Speex | `speex` | yes |
| Windows Media Audio Voice | `wmavoice` | yes |

### Uncompressed (PCM) (36)

| Format | FFmpeg's name | Checked |
|---|---|---|
| PCM 16.8 floating point little-endian | `pcm_f16le` |  |
| PCM 24.0 floating point little-endian | `pcm_f24le` |  |
| PCM 32-bit floating point big-endian | `pcm_f32be` | yes |
| PCM 32-bit floating point little-endian | `pcm_f32le` | yes |
| PCM 64-bit floating point big-endian | `pcm_f64be` |  |
| PCM 64-bit floating point little-endian | `pcm_f64le` |  |
| PCM A-law / G.711 A-law | `pcm_alaw` | yes |
| PCM Archimedes VIDC | `pcm_vidc` |  |
| PCM D-Cinema audio signed 24-bit | `pcm_s24daud` | yes |
| PCM mu-law / G.711 mu-law | `pcm_mulaw` | yes |
| PCM SGA | `pcm_sga` |  |
| PCM signed 16-bit big-endian | `pcm_s16be` | yes |
| PCM signed 16-bit big-endian planar | `pcm_s16be_planar` |  |
| PCM signed 16-bit little-endian | `pcm_s16le` | yes |
| PCM signed 16-bit little-endian planar | `pcm_s16le_planar` | yes |
| PCM signed 16/20/24-bit big-endian for Blu-ray media | `pcm_bluray` |  |
| PCM signed 16/20/24-bit big-endian for DVD media | `pcm_dvd` | yes |
| PCM signed 20-bit little-endian planar | `pcm_lxf` |  |
| PCM signed 24-bit big-endian | `pcm_s24be` | yes |
| PCM signed 24-bit little-endian | `pcm_s24le` | yes |
| PCM signed 24-bit little-endian planar | `pcm_s24le_planar` |  |
| PCM signed 32-bit big-endian | `pcm_s32be` | yes |
| PCM signed 32-bit little-endian | `pcm_s32le` | yes |
| PCM signed 32-bit little-endian planar | `pcm_s32le_planar` |  |
| PCM signed 64-bit big-endian | `pcm_s64be` |  |
| PCM signed 64-bit little-endian | `pcm_s64le` |  |
| PCM signed 8-bit | `pcm_s8` | yes |
| PCM signed 8-bit planar | `pcm_s8_planar` | yes |
| PCM unsigned 16-bit big-endian | `pcm_u16be` |  |
| PCM unsigned 16-bit little-endian | `pcm_u16le` |  |
| PCM unsigned 24-bit big-endian | `pcm_u24be` |  |
| PCM unsigned 24-bit little-endian | `pcm_u24le` |  |
| PCM unsigned 32-bit big-endian | `pcm_u32be` |  |
| PCM unsigned 32-bit little-endian | `pcm_u32le` |  |
| PCM unsigned 8-bit | `pcm_u8` | yes |
| SMPTE 302M | `s302m` | yes |

### ADPCM, mostly game sound (62)

| Format | FFmpeg's name | Checked |
|---|---|---|
| ADPCM 4X Movie | `adpcm_4xm` | yes |
| ADPCM AmuseGraphics Movie AGM | `adpcm_agm` |  |
| ADPCM Argonaut Games | `adpcm_argo` | yes |
| ADPCM CDROM XA | `adpcm_xa` | yes |
| ADPCM Circus | `adpcm_circus` |  |
| ADPCM Creative Technology | `adpcm_ct` | yes |
| ADPCM Electronic Arts | `adpcm_ea` | yes |
| ADPCM Electronic Arts Maxis CDROM XA | `adpcm_ea_maxis_xa` | yes |
| ADPCM Electronic Arts R1 | `adpcm_ea_r1` | yes |
| ADPCM Electronic Arts R2 | `adpcm_ea_r2` | yes |
| ADPCM Electronic Arts R3 | `adpcm_ea_r3` | yes |
| ADPCM Electronic Arts XAS | `adpcm_ea_xas` | yes |
| ADPCM IMA Acorn Escape | `adpcm_ima_escape` |  |
| ADPCM IMA Acorn Replay | `adpcm_ima_acorn` |  |
| ADPCM IMA AMV | `adpcm_ima_amv` | yes |
| ADPCM IMA Capcom's MT Framework | `adpcm_ima_mtf` |  |
| ADPCM IMA CRYO APC | `adpcm_ima_apc` | yes |
| ADPCM IMA Cunning Developments | `adpcm_ima_cunning` | yes |
| ADPCM IMA Dialogic OKI | `adpcm_ima_oki` | yes |
| ADPCM IMA Duck DK3 | `adpcm_ima_dk3` | yes |
| ADPCM IMA Duck DK4 | `adpcm_ima_dk4` | yes |
| ADPCM IMA Electronic Arts EACS | `adpcm_ima_ea_eacs` | yes |
| ADPCM IMA Electronic Arts SEAD | `adpcm_ima_ea_sead` | yes |
| ADPCM IMA Eurocom DAT4 | `adpcm_ima_dat4` |  |
| ADPCM IMA Funcom ISS | `adpcm_ima_iss` | yes |
| ADPCM IMA High Voltage Software ALP | `adpcm_ima_alp` | yes |
| ADPCM IMA HVQM2 | `adpcm_ima_hvqm2` |  |
| ADPCM IMA HVQM4 | `adpcm_ima_hvqm4` |  |
| ADPCM IMA Loki SDL MJPEG | `adpcm_ima_smjpeg` | yes |
| ADPCM IMA Magix | `adpcm_ima_magix` |  |
| ADPCM IMA MobiClip MOFLEX | `adpcm_ima_moflex` |  |
| ADPCM IMA PlayDate | `adpcm_ima_pda` |  |
| ADPCM IMA QuickTime | `adpcm_ima_qt` | yes |
| ADPCM IMA Radical | `adpcm_ima_rad` | yes |
| ADPCM IMA Simon & Schuster Interactive | `adpcm_ima_ssi` | yes |
| ADPCM IMA Ubisoft APM | `adpcm_ima_apm` | yes |
| ADPCM IMA WAV | `adpcm_ima_wav` | yes |
| ADPCM IMA Westwood | `adpcm_ima_ws` | yes |
| ADPCM IMA Xbox | `adpcm_ima_xbox` | yes |
| ADPCM Konami XMD | `adpcm_xmd` |  |
| ADPCM Microsoft | `adpcm_ms` | yes |
| ADPCM MTAF | `adpcm_mtaf` |  |
| ADPCM Nintendo Gamecube AFC | `adpcm_afc` | yes |
| ADPCM Nintendo Gamecube DTK | `adpcm_dtk` | yes |
| ADPCM Nintendo THP | `adpcm_thp` | yes |
| ADPCM Nintendo THP (Little-Endian) | `adpcm_thp_le` | yes |
| ADPCM Playstation | `adpcm_psx` |  |
| ADPCM Playstation C | `adpcm_psxc` |  |
| ADPCM Sanyo | `adpcm_sanyo` | yes |
| ADPCM Shockwave Flash | `adpcm_swf` | yes |
| ADPCM Silicon Graphics N64 | `adpcm_n64` |  |
| ADPCM Sound Blaster Pro 2-bit | `adpcm_sbpro_2` | yes |
| ADPCM Sound Blaster Pro 2.6-bit | `adpcm_sbpro_3` | yes |
| ADPCM Sound Blaster Pro 4-bit | `adpcm_sbpro_4` | yes |
| ADPCM Yamaha | `adpcm_yamaha` | yes |
| ADPCM Yamaha AICA | `adpcm_aica` |  |
| ADPCM Zork | `adpcm_zork` |  |
| G.722 ADPCM | `adpcm_g722` | yes |
| G.726 ADPCM | `adpcm_g726` | yes |
| G.726 ADPCM little-endian | `adpcm_g726le` |  |
| LucasArts VIMA audio | `adpcm_vima` | yes |
| SEGA CRI ADX ADPCM | `adpcm_adx` | yes |

### Other, mostly game sound (25)

| Format | FFmpeg's name | Checked |
|---|---|---|
| 8SVX exponential | `eightsvx_exp` |  |
| 8SVX fibonacci | `eightsvx_fib` |  |
| Amazing Studio Packed Animation File Audio | `paf_audio` | yes |
| Delphine Software International CIN audio | `dsicinaudio` | yes |
| DFPWM1a audio | `dfpwm` | yes |
| Discworld II BMV audio | `bmv_audio` | yes |
| DPCM Cuberoot-Delta-Exact | `cbd2_dpcm` |  |
| DPCM Gremlin | `gremlin_dpcm` |  |
| DPCM id RoQ | `roq_dpcm` |  |
| DPCM Interplay | `interplay_dpcm` |  |
| DPCM Marble WADY | `wady_dpcm` |  |
| DPCM Sol | `sol_dpcm` |  |
| DPCM Squareroot-Delta-Exact | `sdx2_dpcm` |  |
| DPCM Xan | `xan_dpcm` |  |
| DPCM Xilam DERF | `derf_dpcm` |  |
| HCOM Audio | `hcom` |  |
| Interplay ACM | `interplay_acm` |  |
| MACE (Macintosh Audio Compression/Expansion) 3:1 | `mace3` |  |
| MACE (Macintosh Audio Compression/Expansion) 6:1 | `mace6` |  |
| MobiClip FastAudio | `fastaudio` |  |
| QOA (Quite OK Audio) | `qoa` | yes |
| Sierra VMD audio | `vmdaudio` | yes |
| Wave synthesis pseudo-codec | `ffwavesynth` |  |
| Waveform Archiver | `wavarc` |  |
| Westwood Audio (SND1) | `ws_snd1` | yes |


## All 235 containers of the FFmpeg plugin

These are the kinds of file it can open. For music Jupiter goes by the file's extension, and only by those that mean sound and nothing else, so a few rare kinds have to be renamed first.

| Container | FFmpeg's name | File extensions it is known by |
|---|---|---|
| 3DO STR | `3dostr` | str |
| 3GPP AMR | `amr` |  |
| 4X Technologies | `4xm` |  |
| 8088flex TMV | `tmv` |  |
| act | `act` |  |
| Adobe Filmstrip | `filmstrip` | flm |
| ADP | `adp` | adp, dtk |
| AFC | `afc` | afc |
| Amazing Studio Packed Animation File | `paf` |  |
| American Laser Games MM | `mm` |  |
| Apple CAF (Core Audio Format) | `caf` |  |
| Argonaut Games ASF | `argo_asf` |  |
| Argonaut Games BRP | `argo_brp` |  |
| Argonaut Games Creature Shock | `avs` |  |
| Argonaut Games CVG | `argo_cvg` |  |
| ASF (Advanced / Active Streaming Format) | `asf` |  |
| ASF (Advanced / Active Streaming Format) | `asf_o` |  |
| AST (Audio Stream) | `ast` | ast |
| Asterisk raw pcm | `sln` | sln |
| Audible AA format files | `aa` | aa |
| Audio IFF | `aiff` |  |
| AVI (Audio Video Interleaved) | `avi` | avi |
| AVR (Audio Visual Research) | `avr` | avr |
| Beam Software SIFF | `siff` | vb, son |
| Berkeley/IRCAM/CARL Sound Format | `ircam` | sf, ircam |
| Bethesda Softworks VID | `bethsoftvid` |  |
| BFSTM (Binary Cafe Stream) | `bfstm` | bfstm, bcstm |
| Bink | `bink` |  |
| Bink Audio | `binka` | binka |
| Bitmap Brothers JV | `jv` |  |
| Black Ops Audio | `boa` |  |
| BRSTM (Binary Revolution Stream) | `brstm` | brstm |
| Brute Force & Ignorance | `bfi` |  |
| Capcom's MT Framework sound | `fwse` | fwse |
| CD Graphics | `cdg` | cdg |
| Chronomaster DFA | `dfa` |  |
| codec2 .c2 demuxer | `codec2` | c2 |
| Commodore CDXL video | `cdxl` | cdxl, xl |
| Computerized Speech Lab NSP | `nsp` | nsp |
| Creative Voice | `voc` |  |
| CRI AAX | `aax` | aax |
| CRI ADX | `adx` | adx |
| CRI AIX | `aix` | aix |
| CRI HCA | `hca` | hca |
| CRI USM | `usm` | usm |
| CRYO APC | `apc` |  |
| Cryo HNM v4 | `hnm` |  |
| D-Cinema audio | `daud` | 302, daud |
| Delphine Software International CIN | `dsicin` |  |
| Deluxe Paint Animation | `anm` |  |
| Digital Pictures SGA | `sga` | sga |
| Digital Speech Standard (DSS) | `dss` | dss |
| Discworld II BMV | `bmv` | bmv |
| DSD Stream File (DSF) | `dsf` |  |
| DV (Digital Video) | `dv` | dv, dif |
| DXA | `dxa` |  |
| Electronic Arts cdata | `ea_cdata` | cdata |
| Electronic Arts Multimedia | `ea` |  |
| Ensoniq Paris Audio File | `epaf` | paf, fap |
| Eurocom MUSX | `musx` | musx |
| FLV (Flash Video) | `flv` | flv |
| FMOD Sample Bank | `fsb` | fsb |
| Funcom ISS | `iss` |  |
| G.723.1 | `g723_1` | tco, rco, g723_1 |
| G.729 BIT file format | `bit` | bit |
| G.729 raw format demuxer | `g729` | g729 |
| GameCube RSD | `rsd` | rsd |
| GENeric Header | `genh` | genh |
| Gremlin Digital Video | `gdv` |  |
| GXF (General eXchange Format) | `gxf` |  |
| id Cinematic | `idcin` |  |
| id RoQ | `roq` |  |
| IEC 61937 (compressed data in S/PDIF) | `spdif` |  |
| IFF (Interchange File Format) | `iff` |  |
| IFV CCTV DVR | `ifv` | ifv |
| iLBC storage | `ilbc` |  |
| IndigoVision 8000 video | `iv8` |  |
| Interplay ACM | `acm` | acm |
| Interplay C93 | `c93` |  |
| Interplay MVE | `ipmovie` |  |
| IVR (Internet Video Recording) | `ivr` | ivr |
| Konami PS2 MTAF | `mtaf` | mtaf |
| Konami PS2 SVAG | `svag` | svag |
| Konami XMD | `xmd` | xmd |
| KUX (YouKu) | `kux` | kux |
| LAF (Limitless Audio Format) | `laf` | laf |
| LC3 (Low Complexity Communication Codec) | `lc3` | lc3 |
| Lego Mindstorms RSO | `rso` | rso |
| LEGO Racers ALP | `alp` |  |
| live RTMP FLV (Flash Video) | `live_flv` | flv |
| LOAS AudioSyncStream | `loas` |  |
| Loki SDL MJPEG | `smjpeg` | mjpg |
| LucasArts Smush | `smush` |  |
| LVF | `lvf` | lvf |
| Macintosh HCOM | `hcom` |  |
| Magic Lantern Video (MLV) | `mlv` |  |
| Marble WADY | `wady` | way |
| Matroska / WebM | `matroska, webm` | mkv, mk3d, mka, mks, webm |
| Maxis XA | `xa` |  |
| MCA Audio Format | `mca` | mca |
| MD STUDIO audio | `aea` | aea |
| Megalux Frame | `frm` |  |
| Metal Gear Solid: The Twin Snakes | `mgsts` |  |
| Microsoft Paint (MSP)) | `msp` |  |
| Microsoft XMV | `xmv` | xmv |
| Microsoft xWMA | `xwma` |  |
| MIDI Sample Dump Standard | `sds` | sds |
| MobiClip MODS | `mods` | mods |
| MobiClip MOFLEX | `moflex` | moflex |
| Monkey's Audio | `ape` | ape, apl, mac |
| Motion Pixels MVI | `mvi` | mvi |
| MP2/3 (MPEG audio layer 2/3) | `mp3` | mp2, mp3, m2a, mpa |
| MPEG-PS (MPEG-2 Program Stream) | `mpeg` |  |
| MPEG-TS (MPEG-2 Transport Stream) | `mpegts` |  |
| MTV | `mtv` |  |
| Musepack | `mpc` | mpc |
| Musepack SV8 | `mpc8` |  |
| MXF (Material eXchange Format) | `mxf` |  |
| MxPEG clip | `mxg` | mxg |
| NC camera feed | `nc` | v |
| Nippon Telegraph and Telephone Corporation (NTT) TwinVQ | `vqf` | vqf, vql, vqe |
| NIST SPeech HEader REsources | `nistsphere` | nist, sph |
| Nullsoft Streaming Video | `nsv` |  |
| NuppelVideo | `nuv` |  |
| NUT | `nut` | nut |
| Ogg | `ogg` | ogg |
| raw PCM alaw | `pcm_alaw` |  |
| raw PCM f32be | `pcm_f32be` |  |
| raw PCM f32le | `pcm_f32le` |  |
| raw PCM f64be | `pcm_f64be` |  |
| raw PCM f64le | `pcm_f64le` |  |
| raw PCM mulaw | `pcm_mulaw` |  |
| raw PCM s16be | `pcm_s16be` |  |
| raw PCM s16le | `pcm_s16le` |  |
| raw PCM s24be | `pcm_s24be` |  |
| raw PCM s24le | `pcm_s24le` |  |
| raw PCM s32be | `pcm_s32be` |  |
| raw PCM s32le | `pcm_s32le` |  |
| raw PCM s8 | `pcm_s8` |  |
| raw PCM u16be | `pcm_u16be` |  |
| raw PCM u16le | `pcm_u16le` |  |
| raw PCM u24be | `pcm_u24be` |  |
| raw PCM u24le | `pcm_u24le` |  |
| raw PCM u32be | `pcm_u32be` |  |
| raw PCM u32le | `pcm_u32le` |  |
| raw PCM u8 | `pcm_u8` |  |
| raw PCM vidc | `pcm_vidc` |  |
| Phantom Cine | `cine` |  |
| Playstation Portable PMP | `pmp` |  |
| Pro Pinball Series Soundbank | `pp_bnk` |  |
| Psion 3 audio | `wve` |  |
| Psygnosis YOP | `yop` | yop |
| PVF (Portable Voice Format) | `pvf` | pvf |
| QCP | `qcp` |  |
| QOA | `qoa` | qoa |
| QuickTime / MOV | `mov, mp4, m4a, 3gp, 3g2, mj2` | mov, mp4, m4a, 3gp, 3g2, mj2, psp, m4v, m4b, ism, ismv, isma, f4v, avif, heic, heif |
| raw AC-3 | `ac3` | ac3 |
| raw AC-4 | `ac4` | ac4 |
| raw ADTS AAC (Advanced Audio Coding) | `aac` | aac |
| raw AMR-NB | `amrnb` |  |
| raw AMR-WB | `amrwb` |  |
| raw APAC | `apac` | apc |
| raw aptX | `aptx` | aptx |
| raw aptX HD | `aptx_hd` | aptxhd |
| raw big-endian G.726 (\) | `g726` |  |
| raw Bonk | `bonk` | bonk |
| raw codec2 demuxer | `codec2raw` |  |
| raw data | `data` |  |
| raw DFPWM1a | `dfpwm` | dfpwm |
| raw DTS | `dts` | dts |
| raw DTS-HD | `dtshd` | dtshd |
| raw E-AC-3 | `eac3` | eac3, ec3 |
| raw FLAC | `flac` | flac |
| raw G.722 | `g722` | g722, 722 |
| raw G.728 | `g728` | g728 |
| raw GSM | `gsm` | gsm |
| raw little-endian G.726 (\) | `g726le` |  |
| raw lmlm4 | `lmlm4` |  |
| raw MLP | `mlp` | mlp |
| raw OSQ | `osq` | osq |
| raw SBC (low-complexity subband codec) | `sbc` | sbc, msbc |
| raw Shorten | `shn` | shn |
| raw TAK | `tak` | tak |
| raw TrueHD | `truehd` | thd |
| RealMedia | `rm` |  |
| REDCODE R3D | `r3d` |  |
| RedSpark | `redspark` | rsd |
| RKA (RK Audio) | `rka` | rka |
| RL2 | `rl2` |  |
| RPL / ARMovie | `rpl` |  |
| Sample Dump eXchange | `sdx` | sdx |
| Sega DC STR | `dcstr` | str |
| Sega FILM / CPK | `film_cpk` |  |
| Sierra SOL | `sol` |  |
| Sierra VMD | `vmd` |  |
| Silicon Graphics Movie | `mv` |  |
| Simbiosis Interactive IMX | `simbiosis_imx` | imx |
| Simon & Schuster Interactive VAG | `kvag` |  |
| Smacker | `smk` |  |
| SMPTE 337M | `s337m` |  |
| Sony OpenMG audio | `oma` | oma, omg, aa3 |
| Sony Playstation STR | `psxstr` |  |
| Sony PS2 ADS | `ads` | ads, ss2 |
| Sony PS2 VAG | `vag` | vag |
| Sony PS2 VPK | `vpk` | vpk |
| Sony PS3 MSF | `msf` | msf |
| Sony PS3 XVAG | `xvag` | xvag |
| Sony Wave64 | `w64` |  |
| SoX (Sound eXchange) native | `sox` |  |
| Square Enix SCD | `scd` |  |
| Square SVS | `svs` | svs |
| Sun AU | `au` |  |
| SWF (ShockWave Flash) | `swf` |  |
| TechnoTrend PVA | `pva` |  |
| THP | `thp` |  |
| TiVo TY Stream | `ty` | ty, ty+ |
| tri-Ace Audio Container | `ace` |  |
| TTA (True Audio) | `tta` | tta |
| Ubisoft Rayman 2 APM | `apm` |  |
| Video CCTV DAT | `luodat` | dat |
| Video DAV | `dhav` | dav |
| Vividas VIV | `vividas` |  |
| Vivo | `vivo` | viv |
| VR native stream (LXF) | `lxf` |  |
| WAV / WAVE (Waveform Audio) | `wav` |  |
| Waveform Archiver | `wavarc` | wa |
| WavPack | `wv` |  |
| Westwood Studios audio | `wsaud` |  |
| Westwood Studios VQA | `wsvqa` |  |
| Wideband Single-bit Data (WSD) | `wsd` | wsd |
| Windows Television (WTV) | `wtv` |  |
| Wing Commander III movie | `wc3movie` |  |
| Xbox SDNS | `sdns` | sdns |
| Xilam DERF | `derf` | adp |
| Yamaha SMAF | `mmf` |  |
