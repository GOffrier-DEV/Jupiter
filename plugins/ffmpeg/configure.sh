#!/usr/bin/env bash
# Builds FFmpeg's libraries for the Xbox 360: every audio decoder it brings itself, every container that can hold sound, our video decoders (folder own) and the subtitles. Run by build.ps1 in WSL, which needs gcc, make and
# python3. The compiler is the clang of RXDK-360 (RXDK360, or C:\Program Files\RXDK-360). The method is NXEfix's (codec/build/configure.sh).
set -euo pipefail
cd "$(dirname "$0")/build"; version=9.0.2; sum=8c3850283eb25fa026482078a04051e0be17347b09ef81a0849bec15a96e002e
[[ -f ffmpeg-$version.tar.xz ]] || python3 -c "import urllib.request as u; u.urlretrieve('https://ffmpeg.org/releases/ffmpeg-$version.tar.xz', 'ffmpeg-$version.tar.xz')"
echo "$sum  ffmpeg-$version.tar.xz" | sha256sum -c --quiet
mkdir -p ff; python3 ../apply.py ffmpeg-$version.tar.xz ff/src      # WSL's own tar fails on a Windows drive, Python's does not
mkdir -p ff/lib; cd ff/lib; src=../src; cp ../../../own/unmicro.py .
sdk=$(wslpath -u "${RXDK360:-C:\\Program Files\\RXDK-360}"); printf 'sdk=%q\n' "$sdk" > rxdk-env; export TMPDIR=.
printf '#include "config.h"\n#undef HAVE_STRERROR_R\n#define HAVE_STRERROR_R 0\n' > rxdk-error-config.h
# -enable-shrink-wrap=false: every function begins with its frame, see elf2coff.py
# -disable-ppc-cmp-opt: otherwise the compiler takes the result of a 64 bit calculation as a comparison with 0, and the console, which runs in 32 bit mode, looks at the lower half only
cat > rxdk-cc <<'EOS'
#!/usr/bin/env bash
source ./rxdk-env; shopt -s extglob
o=; c=; src=; before=; for a in "$@"; do [[ $before == -o ]] && o=$a; before=$a; case "$a" in -c) c=1;; *.c) src=$a;; esac; done
filter=; [[ $c && $o == *.o && $src == */@(h264*|cabac|h2645*|golomb).c ]] && filter=1      # H.264: -O2 and the assembly filter (own/unmicro.py), which replaces instructions that are slow on this processor
args=(-mllvm -disable-ppc-cmp-opt -mllvm -enable-shrink-wrap=false -Wno-builtin-macro-redefined '-D__FILE__="ffmpeg"'); dep=; before=
for a in "$@"; do
  [[ $before == -MF ]] && dep=$a; before=$a
  case "$a" in
    */libavutil/error.c) args+=(-include rxdk-error-config.h);;     # GNU's strerror_r, FFmpeg expects the POSIX one
    */libswresample/rematrix.c) args+=(-O0);;                       # optimised, the compiler tests 64 bits where the console has 32
  esac
  case "$a" in ./src/*) a=../${a#./};; -I./src|-I./src/*) a=-I../${a#-I./};; src/*) a=../$a;; -Isrc|-Isrc/*) a=-I../${a#-I};; /mnt/?/*) a=${a:5:1}:${a:6};; -I/mnt/?/*) a=-I${a:7:1}:${a:8};; esac     # a Windows program: it cannot follow WSL's link to the source
  [[ $filter && $a == -O3 && $src != *cavlc* ]] && a=-O2
  args+=("$a")
done
inc=$(wslpath -w "$sdk/bin/clang/include")
cc() { "$sdk/bin/clang/bin/clang.exe" --target=powerpc64-unknown-xbox360 -fshort-wchar -ffunction-sections -fdata-sections -D__Picolibc__ -D_GNU_SOURCE -isystem "$inc/config" -isystem "$inc/picolibc" -include picolibc.h -include stdlib.h "$@"; }
if [[ $filter ]]; then
  t=(); for a in "${args[@]}"; do case "$a" in -c) a=-S;; "$o") a=${o%.o}.jx.s;; esac; t+=("$a"); done
  cc "${t[@]}" || exit $?; python3 unmicro.py "${o%.o}.jx.s" "${o%.o}.jy.s" || exit $?
  "$sdk/bin/clang/bin/clang.exe" --target=powerpc64-unknown-xbox360 -c "${o%.o}.jy.s" -o "$o" || exit $?; rm -f "${o%.o}.jx.s" "${o%.o}.jy.s"
else cc "${args[@]}" || exit $?
fi
[[ -z $dep ]] || rm -f "$dep"
EOS
cat > rxdk-ld <<'EOS'
#!/usr/bin/env bash
source ./rxdk-env
args=(); for a in "$@"; do [[ $a == -lm ]] || args+=("$a"); done
exec "$sdk/bin/clang/bin/ld.lld.exe" -e main --gc-sections "${args[@]}" --start-group "$(wslpath -w "$sdk/lib/xbox/libc.a")" "$(wslpath -w "$sdk/lib/xbox/xapilib.a")" rxdk-helpers.a kernel_import.a --end-group
EOS
printf '#!/usr/bin/env bash\nsource ./rxdk-env\nexec "$sdk/bin/clang/bin/llvm-ar.exe" "$@"\n' > rxdk-ar; chmod +x rxdk-cc rxdk-ld rxdk-ar; cmp -s rxdk-cc rxdk-flags || cp rxdk-cc rxdk-flags      # another way of compiling: everything again
"$sdk/bin/clang/bin/clang.exe" --target=powerpc64-unknown-xbox360 -c "$(wslpath -w "$sdk/lib/xbox/kernel_import.s")" -o kernel_import.o; ./rxdk-ar rcs kernel_import.a kernel_import.o
helpers="crtfpr.o crtgpr.o crtvmx.o chkstk.o u64tod.o"; ./rxdk-ar x "$(wslpath -w "$sdk/lib/xbox/libcMT.a")" $helpers; ./rxdk-ar rcs rxdk-helpers.a $helpers

# --enable-gpl: nine decoders of game sound are LGPL, but their authors want them built only this way; Jupiter is GPL anyway.
# The lists come from FFmpeg itself. Left out: the integer twins of decoders that exist with floating point, and what is a picture, a subtitle, a network protocol or an outside library
python3 - $src > lists.sh <<'EOS'
import glob, re, sys
s = sys.argv[1]; read = lambda f: open(s + '/' + f, encoding='utf-8', errors='replace').read()
names = set(re.findall(r'FFCodec ff_(\w+)_decoder;', read('libavcodec/allcodecs.c'))); block = re.search(r'/\* audio codecs \*/(.*?)/\* subtitles \*/', read('libavcodec/allcodecs.c'), re.S)[1]
dec = set(re.findall(r'FFCodec ff_(\w+)_decoder;', block)) | {'dvaudio'}      # most stand together in FFmpeg's list; the others say in their own file that they are sound
for f in glob.glob(s + '/libavcodec/**/*.c', recursive=True): dec |= {n for n, t in re.findall(r'const FFCodec ff_(\w+)_decoder\s*=\s*\{(.*?)\n\};', open(f, encoding='utf-8', errors='replace').read(), re.S) if 'AVMEDIA_TYPE_AUDIO' in t}
twins = {'aac_fixed', 'ac3_fixed', 'mp1', 'mp2', 'mp3', 'mp3adu', 'mp3on4', 'hdr', 'anull'}; dec = sorted(n for n in dec & names - twins if not n.startswith('lib'))
dem = re.findall(r'FFInputFormat\s+ff_(\w+)_demuxer;', read('libavformat/allformats.c'))
no = set('apng apv aqtitle ass av1 avs2 avs3 bitpacked cavsvideo concat dash dirac dnxhd dvbsub dvbtxt evc ffmetadata fits flic gif h261 h263 h264 hevc hls hxvs ico image2 image2pipe image2_alias_pix image2_brender_pix imf ingenient ipu ivf jacosub jpegxl_anim lrc m4v mcc microdvd mjpeg mjpeg_2000 mpegtsraw mpegvideo mpjpeg mpl2 mpsub msnwc_tcp obu pdv pjs rawvideo rcwt realtext rtp rtsp sami sap sbg scc sdp sdr2 ser srt stl subviewer1 subviewer sup tedcaptions tiertexseq tty txd v210 v210x vc1 vc1t vobsub vplayer vvc webm_dash_manifest webp_anim webvtt yuv4mpegpipe bintext xbin adf idf avisynth dvdvideo libgme libmodplug libopenmpt vapoursynth iamf'.split())
dem = [d for d in dem if d not in no and not d.startswith('image_')]
par = ['aac', 'aac_latm', 'ac3', 'adx', 'ahx', 'amr', 'cook', 'dca', 'dolby_e', 'dvaudio', 'flac', 'ftr', 'h264', 'mpeg4video', 'g723_1', 'g729', 'gsm', 'misc4', 'mlp', 'mpegaudio', 'opus', 'sbc', 'sipr', 'tak', 'vorbis', 'xma']
have = set(re.findall(r'FFCodecParser ff_(\w+)_parser;', read('libavcodec/parsers.c'))); par = [p for p in par if p in have]
video = 'mpeg1video mpeg2video wmv1 wmv2 wmv3 vc1 h264'.split(); text = 'ass ssa srt subrip text movtext webvtt dvdsub pgssub'.split(); dec += video + text; dem += ['mpegvideo', 'm4v', 'vc1', 'h264']; par += ['mpegvideo', 'vc1', 'dvdsub']   # films: our decoders and the subtitles
assert 'mpegps' in dem and 'mpegts' in dem and 'asf' in dem and 'matroska' in dem
print('decoders=%s\ndemuxers=%s\nparsers=%s' % (','.join(dec), ','.join(dem), ','.join(par)))
sys.stderr.write('%d decoders, %d containers, %d parsers\n' % (len(dec), len(dem), len(par)))
EOS
. ./lists.sh
options="--arch=ppc64 --target-os=none --enable-cross-compile --cc=./rxdk-cc --cxx=./rxdk-cc --ld=./rxdk-ld --ar=./rxdk-ar --ranlib=true --nm=nm --host-cc=gcc --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network --disable-pthreads --disable-w32threads --disable-os2threads --disable-avdevice --disable-avfilter --disable-swscale --enable-swresample --enable-gpl --disable-asm --disable-inline-asm --disable-debug --disable-iamf --disable-iconv --enable-decoder=$decoders --enable-demuxer=$demuxers --enable-parser=$parsers --enable-bsf=h264_mp4toannexb,extract_extradata"
[[ $(cat .options 2> /dev/null) == "$options" ]] || { $src/configure $options > configure.log      # minutes: only when something changed
sed -i 's/^#define HAVE_INT128 1/#define HAVE_INT128 0/; s/^#define HAVE_THREADS 0/#define HAVE_THREADS 1/; s/^#define HAVE_PTHREADS 0/#define HAVE_PTHREADS 1/; s/^#define HAVE_SYSCONF 1/#define HAVE_SYSCONF 0/' config.h       # the runtime has no 128 bit division; the threads are own/xenon/h264/threads.cpp
sed -i 's/^!HAVE_THREADS=yes/HAVE_THREADS=yes/; s/^!HAVE_PTHREADS=yes/HAVE_PTHREADS=yes/' ffbuild/config.mak
echo "$options" > .options; }
for d in mpeg1video mpeg2video wmv1 wmv2 wmv3 vc1 h264 ass subrip movtext webvtt dvdsub pgssub; do grep -qi "^#define CONFIG_${d}_DECODER 1" config_components.h || { echo "configure left out $d"; exit 1; }; done      # it does so without a word
grep -q "HAVE_BIGENDIAN 1" config.h || { echo "not big-endian: none of our routines would be used"; exit 1; }
# there are no dependency files (a Windows compiler writes them): after a changed header everything is built again
[[ -e .made && ! rxdk-flags -nt .made && -z $(find ../src/lib* ../src/xenon -name '*.h' -newer .made -print -quit) ]] || { make clean > /dev/null 2>&1 || true; touch .made; }
find . -name '*.d' -delete; make -j${JOBS:-9} ECFLAGS="$(sed -n 's/^ECFLAGS=//p' ffbuild/config.mak) -DJX_POOL -I../src/xenon/pthread"
for w in m2 wmv; do n=$(nm libavcodec/*.o 2> /dev/null | grep -c " U jxv_${w}_" || true); [[ $n -gt 9 ]] || { echo "the $w routines are not connected ($n)"; exit 1; }; done
grep -cE '^#define CONFIG_\w+_DECODER 1' config_components.h
