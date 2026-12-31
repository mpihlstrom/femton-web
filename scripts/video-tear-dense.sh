#!/usr/bin/env bash
# Same seed, four times the early budget. Compare within this group only.
set -euo pipefail
export OMP_NUM_THREADS=1 VIDEO_PURE=1 VIDEO_SPLIT_AUDIT=1
bin=$PWD/.wasm-build/fit
root=$PWD/data/tear-video/dense
mkdir "$root"
run(){
    local d=$root/$1
    mkdir -p "$d/qua"
    cp "$root/../late/$1/initial.qua" "$d/"
    awk '{$16=4;print}' "$root/../late/$1/params.txt" >"$d/params.txt"
    ln -s ../../late/source ../../late/frames.bin "$d/"
    (cd "$d" && "$bin/tear-track" >track.csv)
    python3 scripts/video-tear-render.py "$d"
}
run control & a=$!
run direct & b=$!
run sectors & c=$!
VIDEO_TEAR_BORDER=1 run border & e=$!
wait "$a";wait "$b";wait "$c";wait "$e"
