"""Measure contour recovery and prepare the local A/E viewer."""
import json
import sys
import shutil
from pathlib import Path
import numpy as np
import cv2 as cv
from video_velocity import attributes, jumps, coverage

root = Path('data/pure')


def speed(d):
    w,h = map(int,(d/'params.txt').read_text().split()[:2])
    elk = w == 512
    n = w*h
    dest = d/'speed'
    dest.mkdir(exist_ok=True)
    with (d/'frames.bin').open('rb') as binary:
        for i in (range(120,181) if elk else range(1,31)):
            binary.seek(n*(3+19*(i-1)+11))
            v = np.fromfile(binary,'f',2*n).reshape(h,w,2)[::-1]
            if elk:
                v = v[210:350,100:320]
            magnitude = np.hypot(v[:,:,0],v[:,:,1])
            pixels = np.clip(magnitude*255/(6 if elk else 3),0,255).astype('uint8')
            assert cv.imwrite(str(dest/f'{i:04}.png'),pixels)


def process(d):
    k = d.name
    elk = k.startswith('elk')
    scores = np.loadtxt(d/'coherence.csv', delimiter=',', skiprows=1)
    assert len(scores) == (201 if elk else 30)
    rgb, change = scores[:, 2:].mean(axis=0)
    series, strong, edges = [], [], []
    for frame, faces in attributes(d):
        if elk and not 120 <= frame <= 180:
            continue
        if elk:
            faces[:, :6] -= [100, 210]*3
        e = np.array([[*a,*b,v] for a,b,v in jumps(faces)])
        if elk:
            e = e[(np.maximum(e[:,0],e[:,2])>=0)&(np.minimum(e[:,0],e[:,2])<=220)&
                  (np.maximum(e[:,1],e[:,3])>=0)&(np.minimum(e[:,1],e[:,3])<=140)]
        else:
            series.append(coverage(frame, e))
            strong.append(coverage(frame, e[e[:,4]>.75]))
        edges.append(np.rint(e*16).astype(int).ravel().tolist())
    assert len(edges) == (61 if elk else 30)
    summary = [rgb,change]
    if not elk:
        mask = np.array(series)
        summary.extend([100*mask.mean(),100*np.mean(strong),100*(mask[1:] & mask[:-1]).mean()])
    print(k, np.round(summary,3))
    (d/'view.js').write_text('views["'+k+'"]='+json.dumps([summary,edges],separators=(',',':')))


if '--speed' in sys.argv:
    for folder in root.glob('*-A'):
        speed(folder)
    shutil.copy(Path(__file__).with_suffix('.html'),root/'index.html')
elif len(sys.argv)>1:
    process(Path(sys.argv[1]))
else:
    for folder in sorted(root.glob('*-[AE]')):
        process(folder)
        if folder.name.endswith("-A"):
            speed(folder)
    shutil.copy(Path(__file__).with_suffix('.html'),root/'index.html')
