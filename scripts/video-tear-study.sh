#!/usr/bin/env bash
# Replay the archived Yellelk frame pairs, with identical DIS estimates and seed.
set -euo pipefail
export OMP_NUM_THREADS=1 VIDEO_PURE=1 VIDEO_SPLIT_AUDIT=1
bin=$PWD/.wasm-build/fit
src=$PWD/data/pure/elk-E
root=$PWD/data/tear-video
mkdir "$root"
bash scripts/build-fit.sh
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-track.cpp "$bin"/*.o -o "$bin/tear-track"
run(){
    local d=$root/$1
    mkdir "$d" "$d/qua"
    cp "$src/initial.qua" "$d/"
    awk -v mode="$2" '{print $0,mode}' "$src/params.txt" >"$d/params.txt"
    ln -s "$src/source" "$d/source"
    ln -s "$src/frames.bin" "$d/frames.bin"
    (cd "$d" && "$bin/tear-track" >track.csv)
}
run control 0 & a=$!
run direct 1 & b=$!
run sectors 2 & c=$!
VIDEO_TEAR_BORDER=1 run border 1 & e=$!
wait "$a"; wait "$b"; wait "$c"; wait "$e"
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-render.cpp "$bin"/*.o -o "$bin/video-render"
bash scripts/video-tear-late.sh
bash scripts/video-tear-window.sh
bash scripts/video-tear-dense.sh
for group in "$root" "$root/late"; do
    jobs=()
    for mode in control direct sectors border; do
        python3 scripts/video-tear-render.py "$group/$mode" & jobs+=("$!")
    done
    for pid in "${jobs[@]}"; do wait "$pid"; done
done
python3 scripts/video-tear-view.py
