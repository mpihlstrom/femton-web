"""Generate data/points/index.html with local frames and measurements."""
from pathlib import Path
import json
import shutil
import numpy as np
from video_velocity import attributes, jumps, coverage

root = Path('data/points')
stats = {}
edges = {}


def lines(mesh):
    a = mesh.reshape(-1,2)
    b = np.roll(mesh,-1,axis=1).reshape(-1,2)
    keep = (a[:,0]<b[:,0]) | ((a[:,0]==b[:,0]) & (a[:,1]<b[:,1]))
    return np.column_stack((a,b))[keep]


def pack(a):
    return np.rint(a*16).astype(int).ravel().tolist()


def summarize(k, series):
    x = np.asarray(series)
    stats[k] = [round(100*x.mean(),2), round(100*(x[1:] & x[:-1]).mean(),2)]


hits = {}
for i in range(1,31):
    with np.load(root/'fixed'/f'{i:04}.npz') as data:
        base = set(map(tuple,lines(data['base'])))
        for k in data.files:
            e = lines(data[k])
            hits.setdefault(k,[]).append(coverage(i,e))
            diff = set(map(tuple,e))
            edges.setdefault(k,[]).append(pack(e) if k=='base' else [pack(np.array(sorted(base-diff))),pack(np.array(sorted(diff-base)))])
for k,series in hits.items():
    summarize(k,series)
    if k!='base':
        stats[k].append(sum(len(added)//4 for _,added in edges[k]))
    print(k,stats[k],flush=True)

for folder in sorted(root.glob('*-*')):
    if not (folder/'coherence.csv').exists(): continue
    k = folder.name
    elk = k.startswith('elk')
    scores = np.loadtxt(folder/'coherence.csv',delimiter=',',skiprows=1)
    rgb,change = scores[:,2:].mean(axis=0)
    series,strong = [],[]
    edges[k] = []
    for frame,faces in attributes(folder):
        if elk and not 120<=frame<=180: continue
        if elk:
            faces[:,:6] -= [100,210]*3
        e = np.array([[*a,*b,v] for a,b,v in jumps(faces)])
        if elk:
            e = e[(np.maximum(e[:,0],e[:,2])>=0)&(np.minimum(e[:,0],e[:,2])<=220)&
                  (np.maximum(e[:,1],e[:,3])>=0)&(np.minimum(e[:,1],e[:,3])<=140)]
        else:
            series.append(coverage(frame,e))
            strong.append(coverage(frame,e[e[:,4]>.75]))
        edges[k].append(pack(e))
    if elk:
        stats[k]=[]
    else:
        summarize(k,series)
        stats[k].append(round(100*np.mean(strong),2))
    stats[k].extend([round(rgb,2),round(change,2)])
    print(k,stats[k],flush=True)
assert all(f'{field}-{model}' in stats for field in ['exact', 'raw', 'smooth']
           for model in ['center', 'point', 'affine', 'flat'])
assert all(f'elk-{model}' in stats for model in ['point', 'affine'])
(root/'measure.js').write_text('const edges='+json.dumps(edges,separators=(',',':'))+',stats='+json.dumps(stats))
shutil.copy(Path(__file__).with_suffix('.html'),root/'index.html')
