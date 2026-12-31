#!/usr/bin/env bash
set -euo pipefail
export OMP_NUM_THREADS=1 VIDEO_PURE=1 VIDEO_TEAR_BORDER=1 VIDEO_LAYER_SCORE=0 VIDEO_ELK_BRANCH=1
bin=$PWD/.wasm-build/fit
root=$PWD/data/elk-branch
src=$PWD/data/video-sequences/yellelk/sensitive
mkdir "$root"
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-track.cpp "$bin"/*.o -o "$bin/elk-track"
run(){
    local d=$root/$1
    mkdir "$d" "$d/qua"
    ln -s "$src"/{initial.qua,params.txt,frames.bin,source} "$d/"
    (cd "$d"; "$bin/elk-track" 264 >track.csv 2>log)
}
VIDEO_LEGACY_CUT=1 VIDEO_SKIP_HYGIENE=1 run original & a=$!
VIDEO_LEGACY_CUT=1 VIDEO_SKIP_HYGIENE=1 VIDEO_ELK_SUPPRESS=1 run originalMuted & b=$!
run sectors & c=$!
VIDEO_ELK_SUPPRESS=1 run sectorsMuted & d=$!
VIDEO_LEGACY_CUT=1 run hygiene & e=$!
wait "$a";wait "$b";wait "$c";wait "$d";wait "$e"
