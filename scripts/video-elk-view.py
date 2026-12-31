"""Check the replay prefix and prepare a paired view of frames 230–263."""
from concurrent.futures import ThreadPoolExecutor
import csv
import json
from pathlib import Path
import shutil
import subprocess as sp
import tempfile

import cv2 as cv
import numpy as np

cv.setNumThreads(1)
root = Path('data/elk-branch').resolve()
archive = Path('data/video-sequences/yellelk/sensitive').resolve()
renderer = Path('.wasm-build/fit/video-render').resolve()
runs = ['original','originalMuted','hygiene','sectors','sectorsMuted']
first, end = 230, 264
frames = range(first,end)


def same(d, other, i):
    file = f'qua/{i:04}.qua'
    return (d/file).read_bytes() == (other/file).read_bytes()


def render(name):
    d = root/name
    for i in range(first+1):
        assert same(d,archive,i), (name,i)
    print(name,'first difference from archive',next((i for i in frames if not same(d,archive,i)),None))
    (d/'mesh').mkdir(exist_ok=True)
    (d/'wire').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=d) as tmp:
        tmp = Path(tmp)
        (tmp/'params.txt').symlink_to(d/'params.txt')
        (tmp/'qua').mkdir()
        for i in frames:
            (tmp/'qua'/f'{i-first:04}.qua').symlink_to(d/'qua'/f'{i:04}.qua')
        with sp.Popen([str(renderer),str(len(frames))],cwd=tmp,stdout=sp.PIPE) as proc:
            for i in frames:
                size = int.from_bytes(proc.stdout.read(4),'little')
                assert size>0
                pts = np.frombuffer(proc.stdout.read(size*4),'f').reshape(-1,3,2)
                rgb = np.frombuffer(proc.stdout.read(2048*2048*3),'u1').reshape(2048,2048,3)
                img = cv.resize(rgb,(1024,1024),interpolation=cv.INTER_AREA)
                wire = np.zeros((1024,1024,4),'u1')
                cv.polylines(wire,np.rint(pts/2).astype('i'),True,(175,255,168,155),1,cv.LINE_AA)
                wire[:,:,:3] = (175,255,168)
                for k,v in [('mesh',img[:,:,::-1]),('wire',wire)]:
                    assert cv.imwrite(str(d/k/f'{i:04}.png'),v,[cv.IMWRITE_PNG_COMPRESSION,1])
            assert proc.wait()==0
    events = {i:[] for i in frames}
    with (d/'births.csv').open() as f:
        for r in csv.DictReader(f):
            i = int(r['frame'])
            if r['method']=='tear' and i in frames:
                events[i].append([float(r['x']),float(r['y'])])
    return events


with ThreadPoolExecutor(max_workers=5) as pool:
    data = dict(zip(runs,pool.map(render,runs)))
for name in runs:
    d = root/name
    local = [(i,round(x),round(y)) for i in range(231,249) for x,y in data[name][i]
             if 140<=x<190 and 230<=y<300]
    print(name,local)
    if name.endswith('Muted'):
        assert not local
        print('first pair difference',next((i for i in frames if not same(d,root/name[:-5],i)),None))
    errors, rim = [], []
    for i in frames:
        file = f'{i:04}.png'
        ref = cv.imread(str(d/'source'/file)).astype(float)
        img = cv.imread(str(d/'mesh'/file))
        diff = cv.resize(img.astype(float),(512,512),interpolation=cv.INTER_AREA)-ref
        errors.append(np.sqrt((diff[230:300,140:190]**2).mean()))
        rim.append(np.sqrt((diff[230:300,185:215]**2).mean()))
    print(name, 'silhouette band 248 / mean 244:252',round(rim[18],2),round(np.mean(rim[14:23]),2))
    print(name, 'local rendered RMSE 248 / mean 244:252',round(errors[18],2),round(np.mean(errors[14:23]),2))
(root/'events.js').write_text('const events='+json.dumps(data))
shutil.copyfile('scripts/video-elk.html',root/'index.html')
