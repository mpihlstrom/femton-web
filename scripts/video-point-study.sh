#!/usr/bin/env bash
# Run from the repository root with the archived source sequences and starting meshes.
set -euo pipefail
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1
bin=$PWD/.wasm-build/fit
for base in noise-7 motion-mesh; do
    test -f data/$base-unified/frames.bin
    test -f data/$base-unified/initial.qua
done
mkdir data/points
for tool in video-probes video-track video-render; do
    g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/$tool.cpp "$bin"/*.o -o "$bin/$tool"
done
python3 - <<'PY'
from pathlib import Path
import cv2 as cv,numpy as np
cv.setNumThreads(5)
f,b=[cv.DISOpticalFlow_create(cv.DISOPTICAL_FLOW_PRESET_MEDIUM) for _ in range(2)]
y,x=np.indices((192,256))
with open('data/points/raw.bin','wb') as raw,open('data/points/exact.bin','wb') as exact:
 for i in range(31):
  im=cv.imread(f'data/noise-7-unified/source/{i:04}.png')
  gray=cv.cvtColor(im,cv.COLOR_BGR2GRAY)
  for dst in raw,exact: im[::-1,:,::-1].copy().tofile(dst)
  if i:
   for j in [i-1,i]:
    v=np.zeros((192,256,2),'f')
    v[(x-78-3*j)**2+(y-96)**2<45**2,0]=3
    v[::-1].copy().tofile(exact)
   for v in [f.calc(prev,gray,None),-b.calc(gray,prev,None)]:
    v[:,:,1]*=-1
    v[::-1].copy().tofile(raw)
  prev=gray
PY
run() {
  base=noise-7; opts=--circle; file=data/points/$1.bin
  if [[ $1 == elk ]]; then base=motion-mesh;opts=;fi
  if [[ $1 == elk || $1 == smooth ]];then file=data/$base-unified/frames.bin;fi
  d=data/points/$1-$2
  mkdir -p "$d/qua"
  ln -s "$(realpath "$file")" "$d/frames.bin"
  ln -s "$(realpath data/$base-unified/source)" "$d/source"
  cp data/$base-unified/initial.qua "$d/"
  echo "$(cat data/$base/params.txt) 0 1 0 0 0.05 $3 0.15 0 0 $4" > "$d/params.txt"
  (cd "$d" && OMP_NUM_THREADS=1 VIDEO_SAMPLE_TRANSPORT=1 "$bin/video-track" >track.csv)
  python3 scripts/video-coherence.py $opts "$d"
  if [[ $1 != elk ]];then python3 scripts/video-contour-test.py "$d";fi
}
for field in smooth raw exact elk; do
    run "$field" point 1 1 & a=$!
    run "$field" affine 1 0 & b=$!
    if [[ $field != elk ]]; then
        run "$field" flat 0 0
        run "$field" center 0 1
    fi
    wait "$a"
    wait "$b"
done
mkdir -p data/points/reference/qua
cp data/points/smooth-flat/{params.txt,initial.qua} data/points/reference/
(
    cd data/points/reference
    ln -s ../smooth-flat/frames.bin frames.bin
    VIDEO_VELOCITY_CONTROL=1 "$bin/video-track" >track.csv
)
python3 scripts/video-probes.py "$bin/video-probes"
python3 scripts/video-points.py
