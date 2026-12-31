#!/usr/bin/env bash
# Same synthetic 256 x 256 T, different initial spacing. Run after video-crack-color.
set -euo pipefail
export OMP_NUM_THREADS=1
bin=$PWD/.wasm-build/fit
root=$PWD/data/crack
test -f "$root/tflowfine/stats.csv"
run(){
    local d=$root/$1 n=$((256/$2))
    mkdir "$d"
    mkdir "$d"/{qua,field}
    echo "256 256 $(((n+1)*(n+1))) 0" >"$d/params.txt"
    echo "$n 1 0 1 1 $3 2.60 1" >"$d/case.txt"
    echo "4 1" >"$d/substeps.txt"
    echo "1 4" >"$d/colors.txt"
    (cd "$d"; "$bin/video-free" 48 crack >stats.csv)
    python3 scripts/video-free-render.py "$d"
}
run grid4 4 7 & a=$!
run grid2 2 7 & b=$!
run grid2ref 2 4 & c=$!
wait "$a";wait "$b";wait "$c"
python3 scripts/video-crack-view.py
