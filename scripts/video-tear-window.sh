#!/usr/bin/env bash
set -euo pipefail
export OMP_NUM_THREADS=1 VIDEO_PURE=1 VIDEO_SPLIT_AUDIT=1 VIDEO_TEAR_WINDOW=1
bin=$PWD/.wasm-build/fit
root=$PWD/data/tear-video/late
d=$root/window
mkdir "$d" "$d/qua"
cp "$root"/direct/{initial.qua,params.txt} "$d/"
ln -s ../source ../frames.bin "$d/"
(cd "$d" && "$bin/tear-track" >track.csv)
python3 scripts/video-tear-render.py "$d"
