#!/bin/bash
# The core on a PC, against the real servers: ./test.sh [check | link] (link: with your own Discord account, kept in ~/.jupiter-presence)
set -e; here=$(cd "$(dirname "$0")" && pwd); bear="$here/../xbox/build/presence/bearssl"; out=~/.cache/jupiter-presence; mkdir -p $out/o ~/.jupiter-presence
[ -d "$bear" ] || { echo "node presence/fetch.mjs xbox/build/presence first"; exit 1; }
if [ ! -f $out/libbear.a ]; then find "$bear/src" -name '*.c' | xargs -P 8 -I{} sh -c 'gcc -O1 -w -I"$1/inc" -I"$1/src" -c "$2" -o "$3/$(basename "$2" .c).o"' _ "$bear" {} $out/o; ar rcs $out/libbear.a $out/o/*.o; fi
CXX=${CXX:-g++}
$CXX -g -fno-exceptions -fno-rtti -O1 -Wall -Wno-unused-function -Wno-misleading-indentation -fsanitize=address,undefined -fno-sanitize=alignment -I"$bear/inc" "$here/pc.cpp" $out/libbear.a -lpthread -o $out/pc; exec $out/pc "${1:-check}" ~/.jupiter-presence
