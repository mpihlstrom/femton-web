#!/usr/bin/env bash
# Synthetic single-seed crack. Run from repository root.
set -euo pipefail
export OMP_NUM_THREADS=1
bin=$PWD/.wasm-build/fit
root=$PWD/data/crack
mkdir "$root"
bash scripts/build-fit.sh
for task in video-free video-render; do
    g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include "scripts/$task.cpp" "$bin"/*.o -o "$bin/$task"
done
run(){
    local d=$root/$1
    mkdir -p "$d"/{qua,field}
    echo '256 256 289 0' >"$d/params.txt"
    # cells, speed, common drift, seed, equilibrium, hygiene/KDDT/Refract bits, score floor
    echo "16 1 ${6:-0} $2 $3 $4 $5 ${7:-1}" >"$d/case.txt"
    echo "${8:-1} ${9:-0}" >"$d/substeps.txt"
    (cd "$d"; "$bin/video-free" 48 crack >stats.csv)
}
run unseeded 0 1 0 2.60
run direct 1 0 0 2.60
run mean 1 1 0 2.60
run drift 1 1 0 2.60 .25
run plain 0 1 0 0
run early 1 1 0 2.55
run high 1 1 0 2.70
run full 1 1 7 2.60
run refine 1 1 4 2.60
run maintain 1 1 3 2.60
run fullcontrol 0 1 7 2.60
run narrow 1 1 0 2.64
run slower 1 1 4 2.60 0 .25
run slowerfull 1 1 7 2.60 0 .25
run coarse 1 1 7 2.60 0 1 4 0
run fine 1 1 7 2.60 0 1 4 1
run finecontrol 0 1 7 2.60 0 1 4 1
run finedirect 1 0 7 2.60 0 1 4 1
jobs=()
for d in "$root"/*; do python3 scripts/video-free-render.py "$d" & jobs+=("$!"); done
for pid in "${jobs[@]}"; do wait "$pid"; done
python3 scripts/video-crack-view.py
