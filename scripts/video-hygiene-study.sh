#!/usr/bin/env bash
set -euo pipefail
export OMP_NUM_THREADS=1 VIDEO_PURE=1 VIDEO_TEAR_BORDER=1 VIDEO_LAYER_SCORE=0 VIDEO_LEGACY_CUT=1
bin=$PWD/.wasm-build/fit
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-track.cpp "$bin"/*.o -o "$bin/hygiene-track"
base=$PWD/data/video-sequences/yellbighorn
d=$base/hygiene
mkdir "$d" "$d/qua"
ln -s ../initial.qua ../frames.bin ../source ../sensitive/params.txt "$d/"
(cd "$d"; "$bin/hygiene-track" 150 >track.csv)
