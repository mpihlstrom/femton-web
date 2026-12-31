#!/usr/bin/env bash
# Add colour experiments to the existing synthetic crack study.
set -euo pipefail
export OMP_NUM_THREADS=1
bin=$PWD/.wasm-build/fit
root=$PWD/data/crack
test -f "$root/mean/stats.csv"
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-free.cpp "$bin"/*.o -o "$bin/video-free"
run(){
    local d=$root/$1
    mkdir "$d"
    mkdir "$d"/{qua,field}
    echo '256 256 289 0' >"$d/params.txt"
    echo "16 1 0 1 1 $4 2.60 1" >"$d/case.txt"
    if [[ $4 == 7 ]]; then echo '4 1' >"$d/substeps.txt"; fi
    echo "$2 $3" >"$d/colors.txt"
    (cd "$d"; "$bin/video-free" 48 crack >stats.csv)
    python3 scripts/video-free-render.py "$d"
}
jobs=()
for spec in 'iavg 0 2' 'icarry 0 3' 'tdirect 1 0' 'tsector 1 2' 'tcarry 1 3' 'iflow 0 4' 'tflow 1 4'; do
    read -r name shape color <<<"$spec"
    run "$name" "$shape" "$color" 0 & jobs+=("$!")
    run "${name}fine" "$shape" "$color" 7 & jobs+=("$!")
done
for pid in "${jobs[@]}"; do wait "$pid"; done
python3 scripts/video-crack-view.py
python3 scripts/video-crack-color-check.py
