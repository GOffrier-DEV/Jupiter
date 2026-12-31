#!/bin/bash
# The core on a PC: ./test.sh [read|write <server> <user> <file with the password>]. Needs BearSSL: node presence/fetch.mjs xbox/build/presence
set -e; here=$(cd "$(dirname "$0")" && pwd); bear="$here/../../../xbox/build/presence/bearssl"; out=~/.cache/jupiter-presence; mkdir -p $out/o
[ -d "$bear" ] || { echo "node presence/fetch.mjs xbox/build/presence first"; exit 1; }
if [ ! -f $out/libbear.a ]; then find "$bear/src" -name '*.c' | xargs -P 8 -I{} sh -c 'gcc -O1 -w -I"$1/inc" -I"$1/src" -c "$2" -o "$3/$(basename "$2" .c).o"' _ "$bear" {} $out/o; ar rcs $out/libbear.a $out/o/*.o; fi
${CXX:-g++} -g -fno-exceptions -fno-rtti -O1 -Wall -Wno-unused-function -Wno-misleading-indentation -Wno-parentheses -Wno-class-memaccess -fsanitize=address,undefined -fno-sanitize=alignment -I"$bear/inc" "$here/pc.cpp" -x none $out/libbear.a -lpthread -o $out/navi; exec $out/navi "$@"
