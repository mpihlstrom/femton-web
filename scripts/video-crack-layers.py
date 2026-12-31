"""Pack the synthetic I study for offline viewing, including per-corner velocities."""
import base64
import csv
import json
from pathlib import Path
import shutil
import numpy as np

root = Path('data/crack-layers')
runs = {}
for d in sorted(root.iterdir()):
    if not d.is_dir():
        continue
    (d/'view').mkdir(exist_ok=True)
    with (d/'stats.csv').open() as f:
        frames = [{k: int(r[k]) for k in ('step', 'nodes', 'merges')} for r in csv.DictReader(f)]
    assert len(frames) == 49
    with (d/'events.csv').open() as f:
        events = list(csv.DictReader(f))
    for i, frame in enumerate(frames):
        frame['events'] = [[float(r[k]) for k in ('x', 'y', 'low_vx', 'high_vx', 'vx')]
                           for r in events if int(r['step']) == i]
        stem = f'{i:04}'
        assert (d/'frames'/f'{stem}.png').is_file()
        t = np.fromfile(d/'field'/f'{stem}.bin', '<f4').reshape(-1, 3, 4)
        assert np.isfinite(t).all() and (t[:,:,3] == 0).all()
        xy = t[:,:,:2].astype(float)
        assert (np.linalg.det(xy[:,1:] - xy[:,:1]) < 0).all(), (d, i)
        b64 = base64.b64encode(t[:,:,:3].tobytes()).decode()
        (d/'view'/f'{stem}.js').write_text(f'fields["{d.name}/{stem}"]=unpack("{b64}")')
    runs[d.name] = frames
    print(d.name, len(events), 'merges', sum(f['merges'] for f in frames))
(root/'layers.js').write_text('const runs=' + json.dumps(runs))
shutil.copyfile('scripts/video-crack-layers.html', root/'index.html')
