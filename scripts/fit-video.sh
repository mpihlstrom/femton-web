#!/usr/bin/env bash
# Output must be a new directory. See video-fit.md for positional arguments.
set -euo pipefail
cd "$(dirname "$0")/.."
input=${1:-data/yellelk.mp4}
out=${2:-data/yellelk-fit}
width=${3:-512} height=${4:-512} nodes=${5:-500} fps=${6:-30}
# Argument 10 and field 4 of params.txt are reserved for older runs.
if [[ ${10:-0} != 0 ]]; then echo "Ignoring retired argument 10" >&2; fi
start=${7:-3} duration=${8:-0} crop=${9:-square} retention=${11:-0} refract=${12:-0} expansion=${13:-0}
luma=${14:-0} crossings=${15:-0} correction=${16:-0}
# Argument 17 is reserved for older runs.
density=${18:-1} coherence=${19:-0} motion_only=${20:-0} motion_floor=${21:-0}
unified=${22:-0} vote_weight=${23:-0.15} veto=${24:-0} changed_only=${25:-0} points=${26:-0} node_split=${27:-0}
mkdir -p "$(dirname "$out")"
mkdir "$out"
mkdir "$out"/{source,qua}
echo "$width $height $nodes 0 $fps $start $duration $crop $retention $refract $expansion $luma $crossings $correction 0 $density $coherence $motion_only $motion_floor $unified $vote_weight $veto $changed_only $points $node_split" > "$out/params.txt"
if [[ ${28:-} == free ]]; then
    echo "${@:28}" >> "$out/params.txt"
    export VIDEO_STUDIO_FREE=1 VIDEO_PURE=1 VIDEO_TEAR_BORDER=1 VIDEO_LAYER_SCORE=${42:-0} VIDEO_LEGACY_CUT=1
    export VIDEO_POPULATION=contour VIDEO_NULLSPACE=1 VIDEO_CONSEC=open VIDEO_MERGE_SPEED=${46:-1.5} VIDEO_RELAX_COLOR=1
    export VIDEO_GROWTH=${29} VIDEO_MAX_TEARS=${30} VIDEO_MAX_EDGES=${31} VIDEO_MAX_FACES=${32}
    export VIDEO_EDGE_STUDY=${33} VIDEO_REFRACT_LENGTH=${34} VIDEO_REFRACT_JUMP=${35}
    unset VIDEO_INTERIOR VIDEO_REFRACT_COLOR
    if [[ ${43:-auto} != auto ]]; then export VIDEO_REFRACT_COLOR=${43}; fi
    export VIDEO_DECIMATE_COLOR=${44:-6} VIDEO_DECIMATE_MEAN=${45:-5} VIDEO_DECIMATE_ANGLE=${47:-10}
    if [[ ${36} != off ]]; then export VIDEO_INTERIOR=${36}; fi
    export VIDEO_INTERIOR_RGB=${37} VIDEO_INTERIOR_SPEED=${38}
    export VIDEO_RULE=${39} VIDEO_LOSS_RGB=${40} VIDEO_LOSS_MOTION=${41}
fi
bin="$PWD/.wasm-build/fit"
export TMPDIR="$bin/tmp"
stamp="$bin/video-built"
echo Building
if [[ ! -x "$bin/video-start" || ! -x "$bin/video-render" || ! -x "$bin/video-track" || ! -f "$stamp" ]] ||
   [[ -n $(find wasm/src wasm/include scripts/video-*.cpp scripts/video-*.h scripts/build-fit.sh -type f -newer "$stamp" -print -quit) ]]; then
    bash scripts/build-fit.sh
    for name in video-start video-track video-render; do
        g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include "scripts/$name.cpp" \
            "$bin"/*.o -o "$bin/$name"
    done
    touch "$stamp"
fi
echo Sampling
interval=()
limit=()
pad=""
if [[ $duration != 0 ]]; then
    count=$(python3 -c 'import sys; print(int(float(sys.argv[1])*float(sys.argv[2])+.5))' "$duration" "$fps")
    interval=(-t "$duration")
    limit=(-frames:v "$count")
    pad="trim=duration=$duration,tpad=stop_mode=clone:stop_duration=1,"
fi
filter=""
if [[ $crop == square ]]; then filter="crop='min(iw,ih)':'min(iw,ih)':exact=1,"; fi
ffmpeg -v error -nostdin -ss "$start" "${interval[@]}" -protocol_whitelist file,pipe -i "$input" -map 0:v:0 -an \
    "${limit[@]}" -vf "${pad}fps=$fps:start_time=0,${filter}scale=$width:$height:flags=lanczos,setsar=1" -start_number 0 "$out/source/%04d.png"
[[ -s "$out/source/0000.png" ]] || { echo "No frames. Choose a longer interval." >&2; exit 1; }
echo Flow
trap 'rm -f "$out/frames.bin"' EXIT
trap 'exit 143' TERM
python3 scripts/video-input.py "$out"
(
    cd "$out"
    echo Initializing
    OMP_NUM_THREADS=10 "$bin/video-start" > initial.log
    echo Tracking
    OMP_NUM_THREADS=1 "$bin/video-track" > track.csv
)
echo Rendering
python3 -u scripts/video-output.py "$out"
python3 scripts/video-gallery.py "$out"
