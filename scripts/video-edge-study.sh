#!/usr/bin/env bash
set -euo pipefail
export VIDEO_CONSEC=""  # Archived controls, with the original area gate.
export OMP_NUM_THREADS=1 VIDEO_PURE=1 VIDEO_TEAR_BORDER=1 VIDEO_LAYER_SCORE=0 VIDEO_LEGACY_CUT=1 VIDEO_POPULATION=contour
bin=$PWD/.wasm-build/fit
root=$PWD/data/kinetic-refract
mkdir "$root"
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-track.cpp "$bin"/*.o -o "$bin/edge-track"
jobs=()
for clip in yellbighorn yellelk; do
    src=$PWD/data/population/$clip
    base=$root/$clip
    mkdir "$base"
    ln -s "$src"/{start.txt,source,free} "$base/"
    n=$(wc -l <"$src/contour/counts.txt")
    for mode in mixed extra motion color; do
        d=$base/$mode
        mkdir "$d" "$d/qua"
        ln -s "$src/contour"/{initial.qua,frames.bin,source,params.txt} "$d/"
        (cd "$d"; VIDEO_EDGE_STUDY=$mode "$bin/edge-track" "$n" >track.csv 2>log) & jobs+=("$!")
    done
done
for pid in "${jobs[@]}"; do wait "$pid"; done
