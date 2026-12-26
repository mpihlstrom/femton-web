#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p .wasm-build/fit/tmp
export TMPDIR="$PWD/.wasm-build/fit/tmp"
sources=(common/{color,common} complex/{canvas,complex,config,contour,edge,equations,image_mesh,moveconcur,moveconsec,node,trigon} camera state util tool/tools globals)
for src in "${sources[@]}"; do echo "wasm/src/$src.cpp"; done | xargs -P 6 -n 1 bash -ec '
  obj=".wasm-build/fit/$(basename "$1").o"
  if [[ ! -f $obj || $1 -nt $obj ]] || [[ -n $(find wasm/src wasm/include -name "*.h" -newer "$obj" -print -quit) ]]; then
    g++ -O3 -std=c++17 -Iwasm/src -Iwasm/include -c "$1" -o "$obj"
  fi' -
g++ -O3 -std=c++17 -fopenmp -Iwasm/src -Iwasm/include scripts/fit-image.cpp .wasm-build/fit/*.o -o .wasm-build/fit/fit-image
