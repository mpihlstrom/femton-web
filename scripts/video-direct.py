"""Generate the three-column viewer and matched metrics for pure E runs."""
from pathlib import Path
import json
import shutil
import sys
import numpy as np
from video_velocity import attributes, jumps, coverage

root = Path('data/direct')


def process(key):
    clip, mode = key.split('-')
    elk = clip == 'elk'
    d = root/key
    if mode in ('dis', 'local'):
        base = clip if mode == 'dis' else ('elk-local' if elk else 'local')
        d = Path('data/pure')/(base+'-E')
    scores = np.loadtxt(d/'coherence.csv', delimiter=',', skiprows=1)
    track = np.genfromtxt(d/'track.csv', delimiter=',', names=True)[1:]
    assert len(track) == len(scores) == (201 if elk else 30)
    series, strong, meshes = [], [], []
    for frame, faces in attributes(d):
        if elk and not 120 <= frame <= 180:
            continue
        if elk:
            faces[:, :6] -= [100, 210]*3
            x, y = faces[:, :6:2], faces[:, 1:6:2]
            faces = faces[(x.max(1)>=0)&(x.min(1)<=220)&(y.max(1)>=0)&(y.min(1)<=140)]
        e = np.array([[*a,*b,v] for a,b,v in jumps(faces)])
        if not elk:
            series.append(coverage(frame, e))
            strong.append(coverage(frame, e[e[:,4]>.75]))
        meshes.append([np.rint(a*32).astype(int).ravel().tolist() for a in (faces,e)])
    assert len(meshes) == (61 if elk else 30)
    summary = dict(zip(['rgb','temporal'], scores[:,2:].mean(axis=0)))
    for k in ('prev_rmse','advected_rmse','final_rmse','crossings','diagonals','motion_enabled','motion_vetoed'):
        summary[k] = track[k].mean()
    if not elk:
        mask = np.array(series)
        summary.update(rand=100*mask.mean(),strong=100*np.mean(strong),persistent=100*(mask[1:] & mask[:-1]).mean())
    print(key,{k:round(v,3) for k,v in summary.items()},flush=True)
    data = dict(path='../'+str(d.relative_to('data')),summary=summary,meshes=meshes)
    (root/(key+'.js')).write_text('runs["'+key+'"]='+json.dumps(data,separators=(',',':')))
    (root/(key+'.json')).write_text(json.dumps(summary,indent=2))


if __name__ == '__main__':
    shutil.copy(Path(__file__).with_suffix('.html'),root/'index.html')
    for key in sys.argv[1:] or [a+'-'+b for a in ('smooth','elk') for b in ('dis','local','zero','search','neighbors')]:
        process(key)
