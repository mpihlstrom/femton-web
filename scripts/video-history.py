"""Build the local comparison from video-coherence.py output and per-face attributes."""
import json
import sys
from pathlib import Path
import cv2 as cv
import numpy as np
from video_velocity import attributes, overlay

root = Path('data')
five = '--attributes' in sys.argv
page = 'attributes' if five else 'history'
suffixes = (['', '-flat05', '-affine0', '-unified', '-heavy', '-veto', '-mask'] if five else
            ['', '-memory', '-dense', '-error', '-both', '-duo', '-stable'])
stats = {}
for prefix in ['noise-7', 'motion-mesh']:
    elk = prefix == 'motion-mesh'
    for suffix in suffixes:
        path = root / (prefix + suffix)
        if not (path / 'coherence.csv').exists():
            continue
        scores = np.loadtxt(path / 'coherence.csv', delimiter=',', skiprows=1)
        rgb, change = scores[:, 2:].mean(axis=0)
        stats[path.name] = f'RGB {rgb:.2f} · förändring {change:.2f}'.replace('.', ',')
        dest = path / 'inspection-flow'
        dest.mkdir(exist_ok=True)
        for frame, faces in attributes(path):
            if elk and not 120 <= frame <= 180:
                continue
            name = f'{frame:04}.png'
            if (dest / name).exists():
                continue
            img = cv.imread(str(path / 'inspection' / name))
            if elk:
                faces[:, :6] -= [100, 210]*3
            assert cv.imwrite(str(dest / name), overlay(img, faces))
template = Path(__file__).with_name('video-history.html').read_text()
if five:
    template = template.replace('Rörelseminne och koherens', 'RGB och hastighet').replace('history-stats.js', 'attributes-stats.js')
(root / f'{page}-stats.js').write_text('const summary = ' + json.dumps(stats) +
    ', variants = ' + json.dumps(suffixes) + ', five = ' + json.dumps(five))
(root / f'{page}.html').write_text(template)
