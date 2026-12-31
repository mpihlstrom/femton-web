#!/usr/bin/env bash
set -euo pipefail
export OMP_NUM_THREADS=1 VIDEO_PURE=1 VIDEO_TEAR_BORDER=1 VIDEO_LAYER_SCORE=0 VIDEO_LEGACY_CUT=1 VIDEO_POPULATION=contour VIDEO_EDGE_STUDY=mixed
bin=$PWD/.wasm-build/fit
root=$PWD/data/consec-study
mkdir -p "$root"
bash scripts/build-fit.sh
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-track.cpp "$bin"/*.o -o "$bin/consec-track"
jobs=()
for clip in yellbighorn yellelk; do
    src=$PWD/data/kinetic-refract/$clip
    base=$root/$clip
    mkdir -p "$base"
    ln -sfn "$src"/{start.txt,source,mixed} "$base/"
    n=$(wc -l <"$src/mixed/counts.txt")
    for mode in ${MODES:-area transport full open active}; do
        d=$base/$mode
        mkdir "$d" "$d/qua"
        ln -s "$src/mixed"/{initial.qua,frames.bin,source} "$d/"
        if [[ $mode == active ]]; then
            awk '{$23=1;print}' "$src/mixed/params.txt" >"$d/params.txt"
        else
            cp "$src/mixed/params.txt" "$d/"
        fi
        (
            cd "$d"
            unset VIDEO_NULLSPACE
            if [[ $mode == nullspace ]]; then
                export VIDEO_NULLSPACE=1
                mode=open
            fi
            VIDEO_CONSEC=${mode/active/open} "$bin/consec-track" "$n" >track.csv 2>log
        ) & jobs+=("$!")
    done
done
for pid in "${jobs[@]}"; do wait "$pid"; done
