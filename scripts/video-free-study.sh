#!/usr/bin/env bash
# Start from one archived E state. Only the matching corner rows enter the simulation.
set -euo pipefail
export OMP_NUM_THREADS=1
bin=$PWD/.wasm-build/fit
bash scripts/build-fit.sh
for tool in video-free video-render; do
    g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include "scripts/$tool.cpp" "$bin"/*.o -o "$bin/$tool"
done
src=data/pure/elk-E
seed=${1:-153}
[[ $seed =~ ^(0|[1-9][0-9]*)$ ]] || exit 2
root=data/free
if [[ $seed != 153 ]]; then root+=-$seed; fi
printf -v frame '%04d' "$seed"
test -f "$src/qua/$frame.qua"
mkdir "$root"
for name in full inertia refract hygiene kddt sector base; do
    d=$root/$name
    mkdir -p "$d"/{qua,field}
    cp "$src/qua/$frame.qua" "$d/seed.qua"
    cp "$src/params.txt" "$d/"
    grep "^$seed," "$src/velocity.csv" > "$d/seed.csv"
    (cd "$d" && "$bin/video-free" 60 "$name" >stats.csv)
    python3 scripts/video-free-render.py "$d"
done
python3 scripts/video-free-view.py "$seed"
