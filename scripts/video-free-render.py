"""Render each exported mesh and validate its coverage, twins and node count."""
import csv
from pathlib import Path
import subprocess as sp
import sys
import cv2 as cv
import numpy as np

def render(d):
    (d/'frames').mkdir(exist_ok=True)
    stats=list(csv.DictReader((d/'stats.csv').open()))
    w,h=map(int,(d/'params.txt').read_text().split()[:2])
    renderer=Path('.wasm-build/fit/video-render').resolve()
    (d/'counts.txt').write_text(''.join(row['nodes']+'\n' for row in stats))
    with sp.Popen([str(renderer),str(len(stats)),'counts.txt'],cwd=d,stdout=sp.PIPE) as proc:
        for i,row in enumerate(stats):
            n=int.from_bytes(proc.stdout.read(4),'little')
            proc.stdout.read(n*4)
            assert n==6*((d/'field'/f'{i:04}.bin').stat().st_size//48)
            rgb=np.frombuffer(proc.stdout.read(h*w*48),'u1').reshape(4*h,4*w,3)
            img=cv.resize(rgb,(2*w,2*h),interpolation=cv.INTER_AREA)
            assert cv.imwrite(str(d/'frames'/f'{i:04}.png'),img[:,:,::-1])
        if proc.wait(): raise RuntimeError('invalid export')

if __name__=='__main__':
    for folder in sys.argv[1:]:
        render(Path(folder))
