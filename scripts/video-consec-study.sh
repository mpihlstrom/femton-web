#!/usr/bin/env bash
set -euo pipefail
export OMP_NUM_THREADS=1 VIDEO_PURE=1 VIDEO_TEAR_BORDER=1 VIDEO_LAYER_SCORE=0 VIDEO_LEGACY_CUT=1 VIDEO_POPULATION=contour VIDEO_EDGE_STUDY=mixed
bin=$PWD/.wasm-build/fit
root=${STUDY_ROOT:-$PWD/data/consec-study}
mkdir -p "$root"
if [[ -z ${MODES:-} && ( -e $root/yellelk/observed || -e $root/yellbighorn/observed ) ]]; then
    root=$(mktemp -d "$root/run-XXXXXXXX")
fi
echo "Study output $root"
bash scripts/build-fit.sh
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-track.cpp "$bin"/*.o -o "$bin/consec-track"
jobs=()
for clip in yellbighorn yellelk; do
    src=$PWD/data/kinetic-refract/$clip
    base=$root/$clip
    mkdir -p "$base"
    ln -sfn "$src"/{start.txt,source,mixed} "$base/"
    n=$(wc -l <"$src/mixed/counts.txt")
    for mode in ${MODES:-observed}; do
        d=$base/$mode
        mkdir "$d" "$d/qua"
        ln -s "$src/mixed"/{initial.qua,frames.bin,source} "$d/"
        if [[ $mode == active ]]; then
            awk '{$23=1;print}' "$src/mixed/params.txt" >"$d/params.txt"
        else
            cp "$src/mixed/params.txt" "$d/"
        fi
        (
            cd "$d"
            unset VIDEO_RULE VIDEO_NULLSPACE VIDEO_DECIMATE VIDEO_MERGE_SPEED VIDEO_RELAX_COLOR VIDEO_INTERIOR VIDEO_INTERIOR_SPEED
            case "$mode" in
                star|paired|crease|observed|guarded) export VIDEO_RULE=$mode; mode=combinedfine ;;
            esac
            case "$mode" in
                speed) export VIDEO_MERGE_SPEED=1.5; mode=jump ;;
                colorlimit) export VIDEO_RELAX_COLOR=1; mode=jump ;;
                relaxed) export VIDEO_MERGE_SPEED=1.5 VIDEO_RELAX_COLOR=1; mode=jump ;;
                flowfine|bothfine) export VIDEO_INTERIOR=${mode%fine} VIDEO_INTERIOR_SPEED=.2; mode=jump ;;
                rgb|flow|both) export VIDEO_INTERIOR=$mode; mode=jump ;;
                combinedfine) export VIDEO_MERGE_SPEED=1.5 VIDEO_RELAX_COLOR=1 VIDEO_INTERIOR=both VIDEO_INTERIOR_SPEED=.2; mode=jump ;;
                combined) export VIDEO_MERGE_SPEED=1.5 VIDEO_RELAX_COLOR=1 VIDEO_INTERIOR=both; mode=jump ;;
            esac
            if [[ $mode == nullspace ]]; then
                export VIDEO_DECIMATE="" # Archived comparison without decimation.
            fi
            if [[ $mode == jump || $mode == normal ]]; then
                if [[ -z ${VIDEO_RULE:-} ]]; then export VIDEO_DECIMATE=$mode; fi
                mode=nullspace
            fi
            if [[ $mode == nullspace ]]; then
                export VIDEO_NULLSPACE=1
                mode=open
            fi
            VIDEO_CONSEC=${mode/active/open} "$bin/consec-track" "$n" >track.csv 2>log
        ) & jobs+=("$!")
    done
done
for pid in "${jobs[@]}"; do wait "$pid"; done
