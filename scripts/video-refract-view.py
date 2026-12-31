"""Build the Yellelk comparison and export the complete parameter search."""
import csv, json, sys, subprocess
from pathlib import Path
from collections import Counter
import numpy as np

root=Path('data/refract-match')
reference=np.loadtxt(root/'reference/counts.txt', dtype=int)
frames=len(reference)
def records(p):
    with p.open() as f:
        return list(csv.DictReader(f))

def measure(d):
    p=(d/'params.txt').read_text().split()
    free, policy, _, _, _, edgeMode, length, jump, interior, rgb, motion, rule, _, _, _, *extra=p[25:]
    assert free=='free' and policy=='unlimited' and rule in ('observed','paired','star')
    n=np.loadtxt(d/'counts.txt',dtype=int)
    err=n-reference
    track=records(d/'track.csv')
    env=dict(line.split('=',1) for line in (d/'settings.env').read_text().splitlines()) if (d/'settings.env').exists() else {}
    def metric(k):
        return round(float(np.mean([float(r[k]) for r in track[1:]])),3)
    edges=records(d/'edges.csv')
    births=Counter(r['method'] for r in records(d/'births.csv'))
    stats=dict(run=d.name,rule=rule,edgeMode=edgeMode,length=length,jump=jump,color=extra[0] if extra else '',
               interior=interior,rgb=rgb,motion=motion,
               decColor=env.get('VIDEO_DECIMATE_COLOR','6') if rule=='paired' else env.get('VIDEO_DECIMATE_MEAN','5') if rule=='star' else '',
               angle=env.get('VIDEO_DECIMATE_ANGLE','10') if rule=='star' else '',
               decMotion=env.get('VIDEO_MERGE_SPEED','1.5') if rule!='observed' else '',
               mean=round(n.mean(),2),last=int(n[-1]),mae=round(abs(err).mean(),2),rmse=round(np.sqrt(np.mean(err**2)),2),
               maxError=int(abs(err).max()),refract=len(edges),byColor=sum(int(r['color']) for r in edges),
               byMotion=sum(int(r['motion']) for r in edges),mitosis=births['tear'],triangles=births['interior'],
               rgbFit=metric('rgb_rmse'),before=metric('prev_rmse'),transport=metric('advected_rmse'))
    return stats

allruns=[measure(p.parent) for p in sorted(root.glob('*/counts.txt')) if len(p.read_text().split())==frames and (p.parent/'track.csv').read_text().count('\n')==frames+1]
allruns.sort(key=lambda r:r['rmse'])
with (root/'search.csv').open('w') as f:
    w=csv.DictWriter(f,fieldnames=allruns[0])
    w.writeheader()
    w.writerows(allruns)
if not sys.argv[1:]:
    for s in allruns:
        print(s['run'],s['mean'],s['last'],s['mae'],s['rmse'],s['refract'],s['rgbFit'])
    sys.exit()

selected={}
for name in ['reference']+sys.argv[1:]:
    d=root/name
    s=next(r for r in allruns if r['run']==name)
    s['nodes']=np.loadtxt(d/'counts.txt',dtype=int).tolist()
    s['fit']=[float(t['rgb_rmse']) for t in records(d/'track.csv')]
    events=[[] for _ in reference]
    for r in records(d/'births.csv'):
        if r['method']=='tear': continue
        events[int(r['frame'])].append([float(r['x']),float(r['y']),r['method']=='interior'])
    s['events']=events
    selected[name]=s
    if not (d/'wire/0111.png').exists():
        subprocess.run([sys.executable,'scripts/video-output.py',str(d)],check=True)
with (root/'frames.csv').open('w') as f:
    w=csv.writer(f)
    w.writerow(['run','frame','seconds','nodes','rgb_rmse','advected_rmse','refract','triangles','mitosis','short','decimated'])
    for name,s in selected.items():
        d=root/name
        births=Counter((int(r['frame']),r['method']) for r in records(d/'births.csv'))
        dec={int(r['frame']):r for r in records(d/'decimation.csv')}
        for i,r in enumerate(records(d/'track.csv')):
            row=dec.get(i,{})
            w.writerow([name,i,round(6+i/30,6),s['nodes'][i],s['fit'][i],r['advected_rmse'],
                        births[i,'flow'],births[i,'interior'],births[i,'tear'],row.get('short',0),row.get('removed',0)])
(root/'index.html').write_text(Path('scripts/video-refract-view.html').read_text().replace('/*RUNS*/',json.dumps(selected)))
