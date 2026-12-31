#!/usr/bin/env bash
set -euo pipefail
export OMP_NUM_THREADS=1 VIDEO_PURE=1
export VIDEO_TEAR_BORDER=1
# Reproduce the archived six runs before the dedicated short-edge study.
export VIDEO_SKIP_HYGIENE=1 VIDEO_LEGACY_CUT=1
bin=$PWD/.wasm-build/fit
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-track.cpp "$bin"/*.o -o "$bin/layers-track"
run(){
    local src=$PWD/data/video-sequences/$1
    local d=$src/$2
    mkdir "$d" "$d/qua"
    ln -s ../initial.qua ../frames.bin ../source "$d/"
    awk -v mode="$3" '{$25=mode; print}' "$src/params.txt" >"$d/params.txt"
    echo "$4" > "$d/threshold.txt"
    (cd "$d"; VIDEO_LAYER_SCORE="$4" "$bin/layers-track" >track.csv 2>log)
}
jobs=()
for clip in yellelk yellbighorn; do
    base=$PWD/data/video-sequences/$clip
    mkdir -p "$base"
    ln -s "$PWD/data/video-layers/$clip"/{initial.qua,params.txt,frames.bin,source} "$base/"
    run "$clip" off 0 0 & jobs+=("$!")
    run "$clip" normal 2 2.60 & jobs+=("$!")
    run "$clip" sensitive 2 0 & jobs+=("$!")
done
for pid in "${jobs[@]}";do wait "$pid";done
