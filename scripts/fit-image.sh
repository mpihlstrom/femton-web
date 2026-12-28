#!/usr/bin/env bash
# Run from the repo root. Cell size must divide both dimensions.
set -eu
if [[ $# != 6 ]]; then
    echo "Usage: bash scripts/fit-image.sh source.jpg output-prefix cell-size iterations extra-nodes-or-transfer-limit fixed|diagonal|kinetic|redistribute" >&2
    exit 1
fi
root=$(cd "$(dirname "$0")/.." && pwd)
bash "$root/scripts/build-fit.sh"
export TMPDIR="$root/.wasm-build/fit/tmp"
export OMP_NUM_THREADS="${OMP_NUM_THREADS:-8}"
input=$(mktemp "$TMPDIR/source.XXXXXX")
trap 'rm -f "$input"' EXIT
mkdir -p "$(dirname "$2")"
convert "$1" -alpha off -colorspace sRGB -depth 8 "ppm:$input"
"$root/.wasm-build/fit/fit-image" "$input" "${@:2}"
for prefix in "$2" "$2-grid"; do
    convert "$prefix.ppm" "$prefix.png"
    rm -f "$prefix.ppm"
done
