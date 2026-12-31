"""Reopen all .qua files. Store mesh-only renders and a separate wire layer."""
import sys
import subprocess as sp
from pathlib import Path
import cv2 as cv
import numpy as np

cv.setNumThreads(1)
root=Path(sys.argv[1])
count=len(list((root/'source').glob('*.png')))
assert count==len(list((root/'qua').glob('*.qua'))) and count>0
for folder in ['mesh','wire']:
    (root/folder).mkdir(exist_ok=True)
renderer=Path('.wasm-build/fit/video-render').resolve()
with sp.Popen([str(renderer),str(count)],cwd=root,stdout=sp.PIPE) as proc:
    for i in range(count):
        size=int.from_bytes(proc.stdout.read(4),'little')
        assert size>0
        pts=np.frombuffer(proc.stdout.read(size*4),'f').reshape(-1,3,2)
        rgb=np.frombuffer(proc.stdout.read(2048*2048*3),'u1').reshape(2048,2048,3)
        image=cv.resize(rgb,(1024,1024),interpolation=cv.INTER_AREA)
        lines=np.zeros((1024,1024),'u1')
        cv.polylines(lines,np.rint(pts/2).astype('i'),True,255,1,cv.LINE_AA)
        overlay=np.zeros((1024,1024,4),'u1')
        overlay[:,:,:3]=(175,255,168)
        overlay[:,:,3]=lines*.63
        for name,data in [('mesh',image[:,:,::-1]),('wire',overlay)]:
            assert cv.imwrite(str(root/name/f'{i:04}.png'),data,[cv.IMWRITE_PNG_COMPRESSION,1])
    assert proc.wait()==0
