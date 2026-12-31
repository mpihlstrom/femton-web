"""Pack event coordinates and error metrics for synchronized offline review."""
from pathlib import Path
import csv
import json
import shutil
import statistics
import subprocess as sp
import numpy as np

root = Path('data/video-sequences')
def validate_movie(path, count):
    info = json.loads(sp.check_output(['ffprobe','-v','error','-select_streams','v:0',
                                       '-show_entries','stream=nb_frames,r_frame_rate',
                                       '-of','json',str(path)]))['streams'][0]
    assert int(info['nb_frames']) == count and info['r_frame_rate'] == '30/1', (path,info)

def short_edges(d, frames, w, h):
    # Every interior edge occurs twice with opposite orientations.
    # Count one orientation and exclude the four outer sides.
    t = np.loadtxt(d/'velocity.csv', delimiter=',', skiprows=1, usecols=range(7))
    xy = t[:,1:].reshape(-1,3,2)
    a, b = xy, np.roll(xy, -1, axis=1)
    dx, dy = (b-a).transpose(2,0,1)
    boundary = (((dx==0) & ((a[:,:,0]==0)|(a[:,:,0]==w))) |
                ((dy==0) & ((a[:,:,1]==0)|(a[:,:,1]==h))))
    mask = ((dx>0)|((dx==0)&(dy>0))) & (dx*dx+dy*dy<1) & ~boundary
    ids = t[:,0].astype(int)
    counts = np.bincount(ids, weights=mask.sum(axis=1))
    assert len(counts)==len(frames) and ids.min()==1
    for i,frame in enumerate(frames):
        frame['short'] = int(counts[i]) if i else None
    print(d, 'mean short edges',round(counts[1:].mean(),1), 'max',int(max(counts)), 'at',counts.argmax())


series = {}
for clip in ['yellelk', 'yellbighorn']:
    base = root/clip
    w, h = map(int,(base/'params.txt').read_text().split()[:2])
    n = len(list((base/'source').glob('*.png')))
    validate_movie(base/'compare.mp4', n)
    data = series[clip] = dict(w=w,h=h,n=n)
    for mode in ['off','normal','sensitive']:
        d = base/mode
        validate_movie(d/'mesh.mp4', n)
        with (d/'track.csv').open() as f:
            frames = [dict(rgb=round(float(r['rgb_rmse']),3),change=round(float(r['change_rmse'] or 0),3),
                           tear=[],flow=[]) for r in csv.DictReader(f)]
        assert len(frames)==n
        for i in range(n):
            for folder, ext in [('qua','qua'),('wire','png'),('mesh','png')]:
                assert (d/folder/f'{i:04}.{ext}').stat().st_size>0
        with (d/'births.csv').open() as f:
            for row in csv.DictReader(f):
                k = row['method']
                i = int(row['frame'])
                if k in ('tear','flow') and i<n:
                    frames[i][k].append([round(float(row[a]),2) for a in ('dest_x','dest_y')])
        short_edges(d,frames,w,h)
        data[mode] = frames
        print(clip,mode,n, 'tears',sum(len(f['tear']) for f in frames),
              'refract',sum(len(f['flow']) for f in frames),
              'RGB',round(statistics.mean(f['rgb'] for f in frames),3),
              'change',round(statistics.mean(f['change'] for f in frames[1:]),3))
(root/'sequences-full.js').write_text('const series='+json.dumps(series,separators=(',',':')))
shutil.copyfile('scripts/video-layers.html', root/'index.html')
