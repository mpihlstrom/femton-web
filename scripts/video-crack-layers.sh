#!/usr/bin/env bash
# A vertical motion discontinuity, with the right side initially at rest.
set -euo pipefail
export OMP_NUM_THREADS=1
bin=$PWD/.wasm-build/fit
root=$PWD/data/crack-layers
mkdir "$root"
bash scripts/build-fit.sh
for name in video-free video-render; do
    g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include "scripts/$name.cpp" "$bin"/*.o -o "$bin/$name"
done
run(){
    local d=$root/$1
    mkdir "$d"
    mkdir "$d"/{qua,field}
    echo '256 256 289 0' >"$d/params.txt"
    echo "16 $2 -$2 $3 1 $4 $5 0.125" >"$d/case.txt"
    echo "4 1" >"$d/substeps.txt"
    echo "0 4" >"$d/colors.txt"
    echo "8 $6" >"$d/scale.txt"
    (cd "$d"; "$bin/video-free" 48 crack >stats.csv)
    python3 scripts/video-free-render.py "$d"
}
jobs=()
for spec in 'two 1 1 7 2.60 0' 'four 2 1 7 2.60 0' 'eight 4 1 7 2.60 0' 'sensitive 4 1 7 0 0' 'flat 4 1 7 2.60 1' 'flatlow 4 1 7 0 1' 'noseed 4 0 7 2.60 0' 'bare 4 1 0 2.60 0'; do
    read -r name speed seed upkeep score flat <<<"$spec"
    run "$name" "$speed" "$seed" "$upkeep" "$score" "$flat" & jobs+=("$!")
done
for pid in "${jobs[@]}";do wait "$pid";done
python3 scripts/video-crack-layers.py
