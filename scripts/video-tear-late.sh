#!/usr/bin/env bash
# Identical starting geometry to the free study, followed by observed flow.
set -euo pipefail
export OMP_NUM_THREADS=1 VIDEO_PURE=1 VIDEO_SPLIT_AUDIT=1
bin=$PWD/.wasm-build/fit
src=$PWD/data/pure/elk-E
root=$PWD/data/tear-video/late
mkdir "$root" "$root/source"
for i in {158..201}; do
    ln -s "$src/source/$(printf '%04d' "$i").png" "$root/source/$(printf '%04d' "$((i-158))").png"
done
# Skip the incoming DIS pair on the first frame only.
python3 - "$src" "$root" <<'PY'
from pathlib import Path
import sys,shutil
src,root=map(Path,sys.argv[1:])
pixels=512*512
with (src/'frames.bin').open('rb') as f,(root/'frames.bin').open('wb') as g:
    f.seek((3+157*19)*pixels)
    g.write(f.read(3*pixels))
    f.seek(16*pixels,1)
    shutil.copyfileobj(f,g)
assert (root/'frames.bin').stat().st_size==(3+43*19)*pixels
PY
run(){
    local d=$root/$1
    mkdir -p "$d/qua"
    cp "$src/qua/0158.qua" "$d/initial.qua"
    awk -v mode="$2" '{$6=8.2666666667;$7=44/30;print $0,mode}' "$src/params.txt" >"$d/params.txt"
    ln -s ../source ../frames.bin "$d/"
    (cd "$d" && "$bin/tear-track" >track.csv)
}
run control 0 & a=$!
run direct 1 & b=$!
run sectors 2 & c=$!
VIDEO_TEAR_BORDER=1 run border 1 & e=$!
wait "$a"; wait "$b"; wait "$c"; wait "$e"
