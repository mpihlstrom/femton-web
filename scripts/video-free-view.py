"""Pack node paths and corner data for viewing locally, even over file://."""
import base64
import csv
import json
from pathlib import Path
import shutil
import sys
import numpy as np

seed=int(sys.argv[1]) if len(sys.argv)>1 else 153
root=Path('data/free' if seed==153 else f'data/free-{seed}')
params=(root/'full/params.txt').read_text().split()
release=float(params[5])+seed/float(params[4])
modes=['full','inertia','refract','hygiene','kddt','sector','base']
extra=['contour','passes','both']
if all((root/m/'stats.csv').exists() for m in extra):
    modes.extend(extra)
if all((root/m/'stats.csv').exists() for m in ['guard','ends']):
    modes.extend(['guard','ends'])
if all((root/m/'tears.csv').exists() for m in ['tear','bleed']):
    modes.extend(['tear','bleed'])
joint=['joint','interior','meanonly','side']
modes.extend(m for m in joint if (root/m/'tears.csv').exists())
summary={}
for mode in modes:
    d=root/mode
    with (d/'stats.csv').open() as f:
        rows=[{k:float(v) for k,v in row.items()} for row in csv.DictReader(f)]
    assert len(rows)==61
    child=None
    if mode in ('tear','bleed',*joint):
        with (d/'tears.csv').open() as f:
            for event in csv.DictReader(f):
                if event['step']=='1' and event['p']=='92':
                    child=int(event['q'])
                rows[int(event['step'])].setdefault('openings',[]).append([float(event['x']),float(event['y'])])
    paths=[]
    (d/'view').mkdir(exist_ok=True)
    for i,row in enumerate(rows):
        frame=f'{i:04}'
        nodes=np.fromfile(d/'field'/(frame+'.nodes'),'<f4').reshape(-1,3)
        assert len(nodes)==row['nodes']==len(set(nodes[:,0]))
        if i==0:
            initial=nodes[:,0].astype(int).tolist()
            if mode=='full': reference=nodes.copy()
            else: assert np.array_equal(reference,nodes)
        positions={int(k):(x,y) for k,x,y in nodes}
        if child in positions:
            row['child']=list(map(float,positions[child]))
        paths.append(np.array([positions.get(k,(-1,-1)) for k in initial],dtype='<f4'))
        binary=(d/'field'/(frame+'.bin')).read_bytes()
        assert len(binary)==48*(2*len(nodes)-79)
        content=base64.b64encode(binary).decode()
        (d/'view'/(frame+'.js')).write_text(f'fields["{mode}/{frame}"]=unpack("{content}")')
        assert (d/'frames'/(frame+'.png')).exists()
    summary[mode]=rows
    content=base64.b64encode(np.stack(paths).tobytes()).decode()
    (d/'paths.js').write_text(f'paths["{mode}"]=unpack("{content}")')
series='series-joint-'+str(len(modes))+'.js' if 'joint' in modes else 'series-tear.js' if 'tear' in modes else 'series-guard.js' if 'guard' in modes else 'series-motion.js' if 'both' in modes else 'series.js'
(root/series).write_text('const stats='+json.dumps(summary)+',ids='+json.dumps(initial))
# Node ids depend on the release. Pick a nearby landmark in image coordinates.
idx=np.argmin((reference[:,1]-200)**2+(reference[:,2]-259)**2)
example=int(reference[idx,0])
html=Path(__file__).with_name('video-free.html').read_text()
(root/'index.html').write_text(html.replace('series.js',series).replace('@TIME@',f'{release:.3f}'.replace('.',',')).replace('@NODE@',str(example)))
