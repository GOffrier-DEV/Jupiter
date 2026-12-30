#!/usr/bin/env bash
# Builds libass, FreeType, FriBidi, HarfBuzz and libunibreak into one library: libs.sh xbox (libsubs.a for the plugin, with RXDK-360's clang) or libs.sh pc (for the tests, with gcc and g++). Runs in WSL
# The sources come from fetch.py, unpacked in build/subs. -mno-altivec: the processor's vector unit cannot read from odd addresses, and jump.s does not save its registers
set -euo pipefail; cd "$(dirname "$0")"; kind=${1:-xbox}; lib=../build/subs; out=../build/subs/$kind; mkdir -p $out; rm -f $out/failed; [[ -e $lib/fetched ]] || { python3 -I fetch.py libs $lib; touch $lib/fetched; }
ass=$lib/libass-0.17.5/libass; ft=$lib/freetype-2.15.0; bidi=$lib/fribidi-1.0.18/lib; hb=$lib/harfbuzz-15.2.0/src; uni=$lib/libunibreak-8.0.1/src
sdk=$(wslpath -u "${RXDK360:-C:\\Program Files\\RXDK-360}"); inc=$(wslpath -m "$sdk/bin/clang/include")
flags=(-O2 -ffunction-sections -fdata-sections -fno-builtin-malloc -DNDEBUG -w -include prelude.h -I. "-I$ft/include" "-DFT_CONFIG_OPTIONS_H=<ft/ftoption.h>" "-DFT_CONFIG_MODULES_H=<ft/ftmodule.h>" "-DFT_CONFIG_STANDARD_LIBRARY_H=<ft/ftstdlib.h>")
xbox=(--target=powerpc64-unknown-xbox360 -mno-altivec -mllvm -disable-ppc-cmp-opt -mllvm -enable-shrink-wrap=false -fshort-wchar -Wno-builtin-macro-redefined '-D__FILE__="subs"' -D__Picolibc__ -D_GNU_SOURCE); clib=(-isystem "$inc/config" -isystem "$inc/picolibc" -include picolibc.h)
cplus=(-std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics)
if [[ $kind == xbox ]]; then cc=("$sdk/bin/clang/bin/clang.exe" "${xbox[@]}" "${clib[@]}"); cxx=("$sdk/bin/clang/bin/clang.exe" "${xbox[@]}" -nostdinc++ -isystem "$inc/libcxx" "${clib[@]}" "${cplus[@]}"); ar=("$sdk/bin/clang/bin/llvm-ar.exe"); else cc=(gcc -g -D_GNU_SOURCE); cxx=(${CXX_PC:-g++} -g "${cplus[@]}"); ar=(ar); fi
one() {                                                                      # source, further options
  local src=$1 o d; shift; d=$(basename "$(dirname "$src")"); [[ $d != . ]] || d=own; o=$out/${d}_$(basename "${src%.*}").o; [[ $o -nt $src && $o -nt prelude.h && $o -nt libs.sh && $o -nt ass/config.h && $o -nt ft/ftoption.h && $o -nt hb-last.h && ( $src != subs.c || $o -nt subs.h ) ]] && return 0
  if [[ $src == *.cc ]]; then "${cxx[@]}" "${flags[@]}" "$@" -c "$src" -o "$o"; elif [[ $src == *.s ]]; then "$sdk/bin/clang/bin/clang.exe" --target=powerpc64-unknown-xbox360 -c "$src" -o "$o"; else "${cc[@]}" -std=gnu11 "${flags[@]}" "$@" -c "$src" -o "$o"; fi || { echo "failed: $src" | tee -a $out/failed; rm -f "$o"; return 1; }
}
n=0; go() { one "$@" & n=$((n + 1)); if ((n % ${JOBS:-9} == 0)); then wait; fi; }
assflags=(-DHAVE_CONFIG_H -Iass -Ifribidi "-I$ass" "-I$bidi" "-I$hb" "-I$uni")
one "$hb/harfbuzz.cc" -DHB_LEAN -DHB_NO_AAT -DHB_NO_MT '-DHB_CONFIG_OVERRIDE_LAST_H="../../../../subs/hb-last.h"' &
for f in ass ass_arabic_charmap ass_bitmap ass_bitmap_engine ass_blur ass_cache ass_drawing ass_font ass_fontselect ass_library ass_outline ass_parse ass_rasterizer ass_render ass_render_api ass_shaper ass_string ass_strtod ass_utils c/c_be_blur c/c_blend_bitmaps c/c_blur c/c_rasterizer; do x=(); [[ $f != ass_fontselect ]] || x=(-DCONFIG_FONTCONFIG); go "$ass/$f.c" "${assflags[@]}" "${x[@]}"; done
for f in base/ftbase base/ftbitmap base/ftdebug base/ftglyph base/ftinit base/ftstroke base/ftsynth base/ftsystem base/fttype1 cff/cff psaux/psaux pshinter/pshinter psnames/psnames sfnt/sfnt truetype/truetype type1/type1; do go "$ft/src/$f.c" -DFT2_BUILD_LIBRARY; done
for f in "$bidi"/fribidi*.c; do [[ $f == *char-sets* ]] || go "$f" -DHAVE_STRINGIZE=1 -DHAVE_STDLIB_H=1 -DHAVE_STRING_H=1 -DSTDC_HEADERS=1 -DFRIBIDI_BUILD -Ifribidi "-I$bidi"; done
for f in eastasianwidthdef emojidef graphemebreak graphemebreakdata indicconjunctbreakdata linebreak linebreakdata linebreakdef unibreakbase unibreakdef wordbreak wordbreakdata; do [[ -e $uni/$f.c ]] && go "$uni/$f.c"; done
go subs.c "${assflags[@]}" -DCONFIG_FONTCONFIG; [[ $kind == xbox ]] && go jump.s; wait
[[ ! -s $out/failed ]] || exit 1
rm -f $out/libsubs.a; "${ar[@]}" rcs $out/libsubs.a $out/*.o; ls -l $out/libsubs.a | cut -d' ' -f5-
