"""Pack exact split trajectories and population statistics for the local viewer."""
from pathlib import Path
import csv
import json
import math
import shutil
import numpy as np

root = Path('data/population')
data = {}


def rows(d,filename):
    with (d/filename).open() as stream:
        yield from csv.DictReader(stream)


def measure(d,n,w,h,near):
    t = np.loadtxt(d/'velocity.csv',skiprows=1,usecols=range(7),delimiter=',')
    a = t[:,1:].reshape(-1,3,2)
    b = np.roll(a,-1,axis=1)
    lengths = np.linalg.norm(a-b,axis=2)
    double_area = np.abs(np.linalg.det(a[:,1:]-a[:,:1]))
    longest = lengths.max(axis=1)
    ids = t[:,0].astype(int)
    needle = (longest>8)&(longest**2>20*double_area)
    border = ((a[:,:,0]==0)|(a[:,:,0]==w)|(a[:,:,1]==0)|(a[:,:,1]==h))
    assert not ((lengths<=.35)&~border).any(), d
    assert ids.max()==n-1
    touch = [0]*n
    for i,k in zip(*np.where(needle[:,None] & (lengths<1))):
        x,y = tuple(a[i,k]),tuple(b[i,k])
        if (min(x,y),max(x,y)) in near[ids[i]]:
            touch[ids[i]] += 1
    return np.bincount(ids[needle],minlength=n).tolist(),touch


def pack(d,n,w,h):
    nodes = list(map(int,(d/'counts.txt').read_text().split()))
    rgb = [round(float(r['rgb_rmse']),2) for r in rows(d,'track.csv')]
    assert len(nodes)==len(rgb)==n
    births = [[0,0,0] for _ in range(n)]
    for r in rows(d,'births.csv'):
        if r['method'] in ('tear','flow','temporal'):
            births[int(r['frame'])][('tear','flow','temporal').index(r['method'])]+=1
    near = [set() for _ in range(n)]
    relative = {}
    previous = {}
    pairs = {}
    for r in rows(d,'pairs.csv'):
        if not r['gap']: continue
        i = int(r['frame'])
        key = (r['pair'],i)
        x,y = (float(r['px']),float(r['py'])),(float(r['qx']),float(r['qy']))
        delta = (x[0]-y[0],x[1]-y[1])
        if r['phase']=='final' and float(r['gap'])<1:
            near[i].add((min(x,y),max(x,y)))
        if r['phase']=='transport':
            relative[key] = round(math.dist(previous.pop(key),delta),3)
        if r['phase'] != 'before': continue
        previous[key] = delta
        if r['birth']!=r['frame']: continue
        pairs[r['pair']] = dict(start=int(r['birth']),initial=[float(r[k]) for k in ('px','py','qx','qy')],
                                end=n,why='',trace=[])
    needles,touch = measure(d,n,w,h,near)
    print('direct short pair edges on needles',sum(touch),'/',sum(needles))
    for r in rows(d,'lineage.csv'):
        p = pairs[r['id']]
        assert p['start']+len(p['trace'])==int(r['frame'])
        if r['exit']:
            p.update(end=int(r['frame']),why=r['exit'],phase=r['phase'])
        else:
            p['trace'].append([float(r[k]) for k in ('px','py','qx','qy')]+
                              [int(r[k]) for k in ('adjacent','pc','pm','qc','qm','needle')]+[relative[r['id'],int(r['frame'])]])
    assert len(pairs)==sum(b[0] for b in births)
    assert all(p['end']==p['start']+len(p['trace']) for p in pairs.values())
    mature = [p for p in pairs.values() if p['start']+30<n]
    survivors = [p['trace'][30] for p in mature if len(p['trace'])>30]
    close = [r for r in survivors if math.dist(r[:2],r[2:4])<1]
    persist = [p for p in mature if len(p['trace'])>30 and all(math.dist(r[:2],r[2:4])<1 for r in p['trace'][:31])]
    print(d,n,nodes[-1],len(pairs),'mean RGB',round(np.mean(rgb),2),'mean needles',round(np.mean(needles[1:]),1),
          'eligible',len(mature),'survive',len(survivors),'close',len(close),'with needle',sum(r[9] for r in close),
          'persistent',len(persist),'joined by 30',sum(p['why']=='joined' and len(p['trace'])<=30 for p in mature),
          'gone on birth',sum(not p['trace'] for p in pairs.values()),flush=True)
    return dict(touch=touch,nodes=nodes,rgb=rgb,needles=needles,births=births,pairs=pairs)


for clip in ['yellbighorn','yellelk']:
    base=root/clip
    w,h=map(int,(base/'fixed'/'params.txt').read_text().split()[:2])
    n=len(list((base/'source').glob('*.png')))
    data[clip]=dict(w=w,h=h,n=n,offset=int((base/'start.txt').read_text()))
    for mode in ['fixed','contour','free']:
        data[clip][mode]=pack(base/mode,n,w,h)
(root/'study.js').write_text('const study='+json.dumps(data,separators=(',',':')))
shutil.copyfile('scripts/video-population.html',root/'index.html')
