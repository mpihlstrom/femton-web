#!/usr/bin/env bash
# Requires the matched E runs in data/pure, and the native fit objects.
set -euo pipefail
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1
bin=$PWD/.wasm-build/fit
if [[ ! -x "$bin/direct-track" || -n $(find scripts/video-*.h scripts/video-track.cpp "$bin"/*.o -newer "$bin/direct-track" -print -quit) ]]; then
    g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-track.cpp "$bin"/*.o -o "$bin/direct-track"
fi
mkdir data/direct
run() {
    local base=$1 mode=$2 opts=--circle
    local src=data/pure/$base-E d=data/direct/$base-$mode
    if [[ $base == elk ]]; then opts=; fi
    mkdir -p "$d/qua"
    cp "$src"/{initial.qua,params.txt} "$d/"
    ln -s "$(realpath "$src/source")" "$d/source"
    ln -s "$(realpath "$src/frames.bin")" "$d/evaluation.bin"
    ln -s "../$base.rgb" "$d/frames.bin"
    (cd "$d" && VIDEO_PURE=1 VIDEO_DIRECT="$mode" "$bin/direct-track" >track.csv)
    python3 scripts/video-coherence.py $opts "$d"
    if [[ $base != elk ]]; then python3 scripts/video-contour-test.py "$d"; fi
}
jobs=()
for base in smooth elk; do
    python3 - "$base" <<'PY'
import sys
import cv2 as cv
from pathlib import Path
src=Path('data/pure')/(sys.argv[1]+'-E')/'source'
with open('data/direct/'+sys.argv[1]+'.rgb','wb') as out:
    for p in sorted(src.glob('*.png')):
        cv.imread(str(p))[::-1,:,::-1].copy().tofile(out)
PY
    for mode in zero search neighbors; do
        run "$base" "$mode" & jobs+=("$!")
    done
done
for pid in "${jobs[@]}"; do wait "$pid"; done
python3 scripts/video-direct.py
python3 scripts/video-direct-test.py
