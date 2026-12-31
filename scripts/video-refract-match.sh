#!/usr/bin/env bash
# Usage: name rule length motionJump colorThreshold [edgeMode [interior [rgb speed [frames]]]]
set -euo pipefail
cd "$(dirname "$0")/.."
root=data/refract-match
bin=${MATCH_BIN:-$PWD/.wasm-build/fit/refract-track}
if [[ $1 == setup ]]; then
    mkdir -p "$root"
    if [[ ! -e $root/reference ]]; then
        ln -s ../video-studio/72901c73-c9d0-46e3-a67c-f775ff039c52 "$root/reference"
        ln -s reference/{params.txt,source,initial.qua} "$root/"
    fi
    if [[ ! -s $root/frames.bin ]]; then python3 scripts/video-input.py "$root"; fi
    bash scripts/build-fit.sh
    export TMPDIR="$PWD/.wasm-build/fit/tmp"
    for src in video-track video-render; do
        out=$bin
        if [[ $src == video-render ]]; then out=$PWD/.wasm-build/fit/video-render; fi
        g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include "scripts/$src.cpp" .wasm-build/fit/*.o -o "$out"
    done
    exit 0
fi
d=$root/$1
mkdir "$d"
mkdir "$d/qua"
ln -s ../{initial.qua,frames.bin,source} "$d/"
head -1 "$root/params.txt" >"$d/params.txt"
export OMP_NUM_THREADS=1 VIDEO_STUDIO_FREE=1 VIDEO_PURE=1 VIDEO_TEAR_BORDER=1 VIDEO_LAYER_SCORE=0 VIDEO_LEGACY_CUT=1
export VIDEO_POPULATION=contour VIDEO_NULLSPACE=1 VIDEO_CONSEC=open VIDEO_MERGE_SPEED=${VIDEO_MERGE_SPEED:-1.5} VIDEO_RELAX_COLOR=1
export VIDEO_GROWTH=unlimited VIDEO_RULE=$2 VIDEO_REFRACT_LENGTH=$3 VIDEO_REFRACT_JUMP=$4 VIDEO_REFRACT_COLOR=$5 VIDEO_EDGE_STUDY=${6:-mixed}
export VIDEO_INTERIOR_RGB=${8:-120} VIDEO_INTERIOR_SPEED=${9:-2} VIDEO_LOSS_RGB=${8:-120} VIDEO_LOSS_MOTION=${9:-2}
unset VIDEO_INTERIOR
if [[ ${7:-off} != off ]]; then export VIDEO_INTERIOR=$7; fi
echo "free unlimited 0 0 0 $VIDEO_EDGE_STUDY $3 $4 ${7:-off} $VIDEO_INTERIOR_RGB $VIDEO_INTERIOR_SPEED $2 $VIDEO_LOSS_RGB $VIDEO_LOSS_MOTION 0 $5 ${VIDEO_DECIMATE_COLOR:-6} ${VIDEO_DECIMATE_MEAN:-5} $VIDEO_MERGE_SPEED ${VIDEO_DECIMATE_ANGLE:-10}" >>"$d/params.txt"
cd "$d"
env | grep "^VIDEO_" | sort >settings.env
"$bin" "${10:-112}" >track.csv 2>log
