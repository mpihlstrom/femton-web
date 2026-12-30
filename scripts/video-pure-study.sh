#!/usr/bin/env bash
# The previous point study supplies identical starting meshes and flows.
set -euo pipefail
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1
bin=$PWD/.wasm-build/fit
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-track.cpp "$bin"/*.o -o "$bin/pure-track"
if [[ ! -s data/pure/elk-raw/frames.bin ]]; then
    mkdir -p data/pure/elk-raw
    ln -s ../../motion-mesh-unified/source data/pure/elk-raw/source
    cp data/motion-mesh-unified/params.txt data/pure/elk-raw/
    python3 scripts/video-input.py data/pure/elk-raw --raw
fi
g++ -std=c++17 -O3 -fopenmp scripts/video-point-flow.cpp -o "$bin/point-flow"
mkdir data/pure/{local,elk-local}
"$bin/point-flow" 256 192 <data/points/raw.bin >data/pure/local/frames.bin
"$bin/point-flow" 512 512 <data/pure/elk-raw/frames.bin >data/pure/elk-local/frames.bin
run() {
    local name=$1 model=$2 base=$1 opts=--circle
    if [[ $name == local ]]; then base=raw; fi
    if [[ $name == elk* ]]; then base=elk; opts=; fi
    local d=data/pure/$name-$model src=data/points/$base-point
    mkdir -p "$d/qua"
    cp "$src/initial.qua" "$d/"
    if [[ $model == E ]]; then
        cp "$src/params.txt" "$d/"
    else
        sed 's/0.05 1 0.15 0 0 1$/0.05 0 0.15 0 0 0/' "$src/params.txt" >"$d/params.txt"
    fi
    ln -s "$(realpath "$src/source")" "$d/source"
    if [[ $base == elk ]]; then ln -s "$(realpath "$src/frames.bin")" "$d/evaluation.bin"; fi
    if [[ $name == elk-raw || $name == *local ]]; then src=data/pure/$name; fi
    ln -s "$(realpath "$src/frames.bin")" "$d/frames.bin"
    (cd "$d" && VIDEO_PURE=1 "$bin/pure-track" >track.csv)
    python3 scripts/video-coherence.py $opts "$d"
    if [[ $base != elk ]]; then python3 scripts/video-contour-test.py "$d"; fi
}
jobs=()
for field in elk elk-raw elk-local exact raw smooth local; do
    for model in A E; do
        run "$field" "$model" & jobs+=("$!")
    done
done
for pid in "${jobs[@]}"; do wait "$pid"; done
python3 scripts/video-pure.py
