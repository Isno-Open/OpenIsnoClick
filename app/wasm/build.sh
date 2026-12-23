#!/bin/bash
# Le vrai pilote de l'écran (plugin/display) et ses vues, compilés pour le navigateur : app/src/generated/screen.wasm.
# Demande Docker. Usage : app/wasm/build.sh
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
out="$root/app/src/generated"; mkdir -p "$out"
work="$(mktemp -d)"; trap 'rm -r "$work"' EXIT
python3 -B "$root/tools/gen_screen.py" c "$work/shows.c" 96 96
docker run --rm -u "$(id -u):$(id -g)" -v "$root":/r:ro -v "$work":/w emscripten/emsdk:4.0.22 emcc -Oz -flto -std=gnu17 -Wall -Wextra -Wno-unused-parameter -Wno-enum-conversion \
  -sSTANDALONE_WASM --no-entry -sTOTAL_STACK=16384 -sINITIAL_MEMORY=262144 -sALLOW_MEMORY_GROWTH=0 -sMALLOC=emmalloc \
  -I/r/plugin -I/r/plugin/display /r/app/wasm/host.c /r/app/wasm/design.c /w/shows.c /r/plugin/display/oic_{display,font,panel,show,view}.c -o /w/screen.wasm
cp "$work/screen.wasm" "$out/screen.wasm"; ls -l "$out/screen.wasm"
