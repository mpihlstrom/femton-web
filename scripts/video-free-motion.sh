#!/usr/bin/env bash
# Extend the existing release study, keeping the baseline and its seeds.
set -euo pipefail
export OMP_NUM_THREADS=1
bin=$PWD/.wasm-build/fit
root=data/free-158
bash scripts/build-fit.sh
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-free.cpp "$bin"/*.o -o "$bin/video-free"
run() {
    local d=$root/$1
    mkdir "$d"
    mkdir "$d"/{qua,field}
    cp "$root"/kddt/{seed.qua,seed.csv,params.txt} "$d/"
    (cd "$d" && "$bin/video-free" 60 "$1" >stats.csv)
    python3 scripts/video-free-render.py "$d"
}
pids=()
modes=(contour passes both)
if [[ ${1:-} == guard ]]; then modes=(guard ends); fi
if [[ ${1:-} == tear ]]; then modes=(tear bleed); fi
if [[ ${1:-} == joint ]]; then modes=(joint interior); fi
if [[ ${1:-} == side ]]; then modes=(meanonly side); fi
for name in "${modes[@]}"; do
    run "$name" &
    pids+=("$!")
done
for pid in "${pids[@]}"; do wait "$pid"; done
python3 scripts/video-free-view.py 158
