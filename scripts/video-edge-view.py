"""Measure contour selection, skinny faces and unexecuted transport."""
import csv
import json
import shutil
from collections import Counter
from pathlib import Path
import numpy as np

import sys
consec = '--consec' in sys.argv
root = Path('data/consec-study' if consec else 'data/kinetic-refract')
modes = ['mixed','area','transport','full','open','active'] if consec else ['free','mixed','extra','motion','color']
if consec and all((root/c/'nullspace/mesh.mp4').is_file() for c in ('yellelk','yellbighorn')):
    modes.append('nullspace')
result = {}


def rows(d, name):
    with (d/name).open() as f:
        yield from csv.DictReader(f)


def measure(d, n):
    t = np.loadtxt(d/'velocity.csv', delimiter=',', skiprows=1, usecols=range(7))
    xy = t[:, 1:].reshape(-1, 3, 2)
    longest = np.linalg.norm(xy-np.roll(xy,-1,axis=1),axis=2).max(axis=1)
    area2 = np.abs(np.linalg.det(xy[:,1:]-xy[:,:1]))
    needle = (longest > 8) & (longest**2 > 20*area2)
    ids = t[:,0].astype(int)
    triangles = np.bincount(ids, minlength=n)
    skinny = np.bincount(ids[needle], minlength=n)
    if not consec:
        return triangles, skinny, [[] for _ in range(n)]
    # Same geometric footprint, irrespective of corner ordering or recycled IDs.
    footprints = [set() for _ in range(n)]
    for i,coords in zip(ids[needle],xy[needle]):
        footprints[i].add(tuple(sorted(map(tuple,coords))))
    run = {}
    still = []
    for faces in footprints:
        run = {key:run.get(key,0)+1 for key in faces}
        still.append([[round(float(x),2) for pt in key for x in pt]
                      for key,age in run.items() if age>=10])
    return triangles, skinny, still


for clip in ['yellbighorn','yellelk']:
    base = root/clip
    w,h = map(int,(base/'mixed/params.txt').read_text().split()[:2])
    n = len(list((base/'source').glob('*.png')))
    start = int((base/'start.txt').read_text())
    data = result[clip] = dict(w=w,h=h,n=n,start=start)
    for mode in modes:
        d = base/mode
        nodes = list(map(int,(d/'counts.txt').read_text().split()))
        frames = [dict(rgb=round(float(r['rgb_rmse']),3),cuts=[],blocked=[],inner=[]) for r in rows(d,'track.csv')]
        assert len(frames)==len(nodes)==n
        triangles, skinny, still = measure(d,n)
        for i,f in enumerate(frames):
            if consec: f.update(still=still[i],inactive=0)
            f.update(nodes=nodes[i],needles=int(skinny[i]),share=round(100*skinny[i]/triangles[i],2) if i else None)
            for k,ext in [('mesh','png'),('wire','png'),('qua','qua')]:
                assert (d/k/f'{i:04}.{ext}').stat().st_size>0
            if mode=='mixed':
                assert (d/'qua'/f'{i:04}.qua').read_bytes()==(Path('data/population')/clip/'contour/qua'/f'{i:04}.qua').read_bytes()
        for r in rows(d,'births.csv'):
            if r['method']=='temporal':
                frames[int(r['frame'])]['inner'].append([float(r['x']),float(r['y'])])
            if r['method']=='flow' and mode=='free':
                frames[int(r['frame'])]['cuts'].append([float(r['x']),float(r['y']),0,0])
        reasons = Counter()
        if mode!='free':
            for r in rows(d,'edges.csv'):
                kind = int(r['color'])+2*int(r['motion'])
                assert kind and float(r['length'])>=8
                if mode=='motion' or int(r['extra']): assert kind&2
                if mode=='color': assert kind&1
                frames[int(r['frame'])]['cuts'].append([float(r['x']),float(r['y']),kind,int(r['extra'])])
            for r in rows(d,'blocked.csv'):
                why = int(r['reasons'])
                reasons[why]+=1
                frames[int(r['frame'])]['blocked'].append([round(float(r['x']),2),round(float(r['y']),2),why])
        if consec:
            assert not any(f['inner'] for f in frames)
            for f,r in zip(frames,rows(d,'track.csv')):
                f['crossings'] = int(r['crossings'])
                f['corrections'] = int(r['correction_flips'])
                f['chains'] = f['contacts'] = 0
            if mode != 'mixed':
                for f,r in zip(frames,rows(d,'kinetic.csv')):
                    f['inactive'] = int(r.get('inactive',0))
                    f['chains'] = int(r['chains'])
                    f['contacts'] = int(r['contacts'])
            print('transport, correction, chains, contacts',*[sum(r[k] for r in frames) for k in ('crossings','corrections','chains','contacts')])
        if consec and mode in ('open','nullspace') and clip=='yellbighorn' and (d/'horn.csv').exists():
            for f,r in zip(frames,rows(d,'horn.csv'),strict=True):
                for key in ('colored','region','empty','under','needles','short_thin'):
                    f['horn_'+key]=int(r[key])
        data[mode] = frames
        kinds = Counter(c[2] for f in frames for c in f['cuts'])
        print(clip,mode,nodes[-1],round(np.mean([f['rgb'] for f in frames]),2),
              *(['inactive',sum(f['inactive'] for f in frames),'still %',round(100*sum(map(len,still))/skinny.sum(),2)] if consec else []),'needles %',round(100*skinny.sum()/triangles.sum(),1),'cuts',dict(kinds),
              'extra',sum(c[3] for f in frames for c in f['cuts']),
              'blocked',sum(reasons.values()),'only area',reasons[2],'multi',sum(v for k,v in reasons.items() if k&4),flush=True)
(root/'measurements.js').write_text('const study='+json.dumps(result,separators=(',',':')))
shutil.copyfile('scripts/video-edge.html',root/'index.html')
