"""Reopen all .qua exports in batches, allowing tracking to run concurrently."""
import os
import subprocess as sp
import time
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from concurrent.futures import ThreadPoolExecutor

import cv2 as cv
import numpy as np

cv.setNumThreads(1)
root = Path('data/video-sequences').resolve()
renderer = Path('.wasm-build/fit/video-render').resolve()
modes = ['off', 'normal', 'sensitive']


def render(d, limit=None):
    w, h = map(int, (d/'params.txt').read_text().split()[:2])
    n = len(list((d/'source').glob('*.png')))
    if limit is not None:
        n = min(n, limit)
    for name in ['mesh', 'wire']:
        (d/name).mkdir(exist_ok=True)
    for first in range(0, n, 24):
        end = min(first+24, n)
        if all((d/k/f'{i:04}.png').is_file() for k in ['wire', 'mesh'] for i in range(first, end)):
            continue
        deadline = time.monotonic()+180
        while sum(1 for _ in (d/'track.csv').open()) < end+1:
            if time.monotonic() > deadline:
                raise TimeoutError(d)
            time.sleep(1)
        with TemporaryDirectory(dir=d) as tmp:
            tmp = Path(tmp)
            (tmp/'params.txt').symlink_to(d/'params.txt')
            (tmp/'qua').mkdir()
            for i in range(first,end):
                (tmp/'qua'/f'{i-first:04}.qua').symlink_to(d/'qua'/f'{i:04}.qua')
            args = [str(renderer),str(end-first)]
            if (d/'counts.txt').exists():
                counts = (d/'counts.txt').read_text().split()[first:end]
                (tmp/'counts.txt').write_text(' '.join(counts))
                args.append('counts.txt')
            with sp.Popen(args,cwd=tmp,stdout=sp.PIPE) as proc:
                for i in range(first,end):
                    size = int.from_bytes(proc.stdout.read(4),'little')
                    assert size>0, (i,d)
                    pts = np.frombuffer(proc.stdout.read(size*4),'f').reshape(-1,3,2)
                    rgb = np.frombuffer(proc.stdout.read(4*w*4*h*3),'u1').reshape(4*h,4*w,3)
                    image = cv.resize(rgb,(2*w,2*h),interpolation=cv.INTER_AREA)
                    wire = np.zeros((2*h,2*w,4),'u1')
                    cv.polylines(wire,np.rint(pts/2).astype('i'),True,(175,255,168,155),1,cv.LINE_AA)
                    wire[:,:,:3] = (175,255,168)
                    for name,data in [('mesh',image[:,:,::-1]),('wire',wire)]:
                        assert cv.imwrite(str(d/name/f'{i:04}.png'),data,[cv.IMWRITE_PNG_COMPRESSION,1])
                assert proc.wait()==0
        print(d, end, flush=True)
    sp.run(['ffmpeg','-v','error','-y','-threads','2','-framerate','30','-i','mesh/%04d.png',
            '-c:v','libx264','-preset','veryfast','-threads','3','-crf','15','-pix_fmt','yuv420p',
            '-movflags','+faststart','mesh.mp4'],cwd=d,check=True)


if sys.argv[1:] in (['--default'], ['--consec'], ['--nullspace'], ['--decimate'], ['--interior'], ['--fine'], ['--combinedfine'], ['--rules'], ['--observed']):
    root = Path(os.environ.get('STUDY_ROOT','data/consec-study')).resolve()
    modes = {'--default':['observed'], '--consec':['area','transport','full','open','active'],
             '--nullspace':['nullspace'], '--decimate':['jump','normal'],
             '--rules':['star','paired','crease'], '--observed':['observed','guarded'],
             '--combinedfine':['combinedfine'], '--fine':['flowfine','bothfine'],
             '--interior':['speed','colorlimit','relaxed','rgb','flow','both','combined']}[sys.argv[1]]
    with ThreadPoolExecutor(max_workers=6) as pool:
        list(pool.map(render, [root/c/m for c in ['yellelk','yellbighorn'] for m in modes]))
    sys.exit(0)

if sys.argv[1:] in (['--population'], ['--edges']):
    edges = sys.argv[1] == '--edges'
    root = Path('data/kinetic-refract' if edges else 'data/population').resolve()
    modes = ['mixed','extra','motion','color'] if edges else ['fixed','contour','free']
    with ThreadPoolExecutor(max_workers=6) as pool:
        list(pool.map(render, [root/c/m for c in ['yellelk','yellbighorn'] for m in modes]))
    sys.exit(0)

if sys.argv[1:] == ['--hygiene']:
    render(root/'yellbighorn'/'hygiene', 150)
    sys.exit(0)

with ThreadPoolExecutor(max_workers=6) as pool:
    list(pool.map(render, [clip/mode for clip in root.iterdir() if clip.is_dir() for mode in modes]))


def compare(base):
    w, h = map(int,(base/'params.txt').read_text().split()[:2])
    args = ['ffmpeg','-v','error','-y','-filter_complex_threads','3']
    filters = []
    labels = ['Källa','Utan tudelning','Grundregel  2,60','Känslig  0']
    for i, folder in enumerate(['source']+[m+'/mesh' for m in modes]):
        args += ['-threads','1','-framerate','30','-i',folder+'/%04d.png']
        filters.append(f'[{i}:v]scale={w*2}:{h*2}:flags=lanczos,setsar=1,'
                       f'pad=iw:ih+40:0:40:color=0x131719,'
                       f"drawtext=font=Sans:text='{labels[i]}':fontsize=23:x=14:y=8:fontcolor=white[v{i}]")
    filters.append('[v0][v1][v2][v3]xstack=inputs=4:layout=0_0|w0_0|0_h0|w0_h0[out]')
    sp.run(args+['-filter_complex',';'.join(filters),'-map','[out]','-c:v','libx264','-preset','veryfast',
                 '-threads','5','-crf','16','-pix_fmt','yuv420p','-movflags','+faststart','compare.mp4'],
           cwd=base,check=True)


with ThreadPoolExecutor(max_workers=2) as pool:
    list(pool.map(compare, [root/'yellelk',root/'yellbighorn']))
