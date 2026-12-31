#!/usr/bin/env bash
set -euo pipefail
bin=$PWD/.wasm-build/fit
root=$PWD/data/video-layers
mkdir "$root"
bash scripts/build-fit.sh
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-render.cpp "$bin"/*.o -o "$bin/video-render"
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-start.cpp "$bin"/*.o -o "$bin/layers-start"
prep(){
    local d=$root/$1
    mkdir -p "$d/source"
    echo "$2 $3 1500 0 30 0 0 $4 0 7 0 0 1 0 0 4 0 0 0.05 1 0.15 0 0 1 2" >"$d/params.txt"
    ffmpeg -v error -nostdin -i "data/$1.mp4" -an -vf "fps=30:start_time=0,${5}scale=$2:$3:flags=lanczos,setsar=1" -start_number 0 "$d/source/%04d.png"
    python3 scripts/video-input.py "$d"
    (cd "$d"; OMP_NUM_THREADS=8 "$bin/layers-start" >initial.log)
}
prep yellelk 512 512 square 'crop=ih:ih,' & a=$!
prep yellbighorn 480 270 full '' & b=$!
wait "$a";wait "$b"
