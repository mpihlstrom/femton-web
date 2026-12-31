"""Pack exact mesh coordinates and diagnostic equilibrium masks for file://."""
import base64
import csv
import json
from pathlib import Path
import shutil
import numpy as np

root=Path('data/crack')
runs={}
for d in sorted(root.iterdir()):
    if not d.is_dir(): continue
    (d/'view').mkdir(exist_ok=True)
    with (d/'stats.csv').open() as f:
        frames=[{k:float(v) for k,v in row.items()} for row in csv.DictReader(f)]
    assert len(frames)==49
    drift=float((d/'case.txt').read_text().split()[2])
    with (d/'events.csv').open() as f:
        events=list(csv.DictReader(f))
    for i,frame in enumerate(frames):
        frame['events']=[[float(r[k]) for k in ['x','y','seed','touches','score','substep']]
                         for r in events if int(r['step'])==i]
        stem=f'{i:04}'
        assert (d/'frames'/f'{stem}.png').is_file()
        t=np.fromfile(d/'field'/f'{stem}.bin','<f4').reshape(-1,3,4)
        xy=t[:,:,:2].astype(float)
        v=t[:,:,2:]-[drift,0]
        neutral=(np.abs(v)<1e-8).all(axis=(1,2))
        points=xy[neutral]
        frame['extent']=float(np.ptp(points[:,:,1])) if len(points) else 0
        frame['area']=float(np.linalg.det(points[:,1:]-points[:,0:1]).sum()*-.5)
        mesh=np.column_stack([xy.reshape(-1,6),neutral]).astype('<f4')
        b64=base64.b64encode(mesh.tobytes()).decode()
        (d/'view'/f'{stem}.js').write_text(f'fields["{d.name}/{stem}"]=unpack("{b64}")')
    runs[d.name]=frames
    print(d.name,len(events),round(frames[-1]['extent'],1),round(frames[-1]['area'],1))
for mode,n in [('mean',15),('direct',1),('unseeded',0),('fine',131),('coarse',7),('finecontrol',0),('finedirect',1)]:
    events=[e for f in runs[mode] for e in f['events']]
    assert len(events)==n and all(e[2] or e[3] for e in events)
series='scale-series.js' if 'grid2ref' in runs else 'color-series.js' if 'tflowfine' in runs else 'series.js'
(root/series).write_text('const runs='+json.dumps(runs,separators=(',',':')))
html=Path(__file__).with_name('video-crack.html').read_text()
(root/'index.html').write_text(html.replace('src="series.js"',f'src="{series}"'))
