#!/usr/bin/env bash
set -euo pipefail
export VIDEO_CONSEC=""  # Archived controls, with the original area gate.
export OMP_NUM_THREADS=1 VIDEO_PURE=1 VIDEO_TEAR_BORDER=1 VIDEO_LAYER_SCORE=0 VIDEO_LEGACY_CUT=1
bin=$PWD/.wasm-build/fit
root=$PWD/data/population
mkdir -p "$root"
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-track.cpp "$bin"/*.o -o "$bin/pop-track"
jobs=()
for spec in 'yellbighorn 0 150' 'yellelk 200 92'; do
    read -r clip start n <<<"$spec"
    src=$PWD/data/video-sequences/$clip
    base=$root/$clip
    mkdir "$base" "$base/source"
    echo "$start" >"$base/start.txt"
    if ((start)); then
        cp "$src/off/qua/0200.qua" "$base/initial.qua"
        python3 - "$src" "$base" "$start" <<'PY'
import sys,shutil
from pathlib import Path
src,base=map(Path,sys.argv[1:3])
with (src/'frames.bin').open('rb') as f,(base/'frames.bin').open('wb') as g:
    f.seek((3+(int(sys.argv[3])-1)*19)*512*512)
    g.write(f.read(3*512*512))
    f.seek(16*512*512,1)
    shutil.copyfileobj(f,g)
PY
    else
        ln -s "$src"/{frames.bin,initial.qua} "$base/"
    fi
    for ((i=0;i<n;i++)); do
        ln -s "$src/source/$(printf '%04d' $((i+start))).png" "$base/source/$(printf '%04d' "$i").png"
    done
    for mode in fixed free contour; do
        d=$base/$mode
        mkdir "$d" "$d/qua"
        ln -s ../initial.qua ../frames.bin ../source "$src/sensitive/params.txt" "$d/"
        (cd "$d"; VIDEO_POPULATION="$mode" "$bin/pop-track" "$n" >track.csv 2>log) & jobs+=("$!")
    done
done
for pid in "${jobs[@]}"; do wait "$pid"; done
