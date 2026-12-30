"""Generate motion overlays and triptych comparisons for the KDDT experiment."""
import shutil
from pathlib import Path
import cv2 as cv
import numpy as np
from video_velocity import attributes, overlay

root = Path('data')
for clip in ['noise-7', 'motion-mesh']:
    elk = clip == 'motion-mesh'
    d = root / (clip + '-kddt')
    target = d / 'inspection-flow'
    target.mkdir(exist_ok=True)
    for i, faces in attributes(d):
        if elk and not 120 <= i <= 180:
            continue
        name = f'{i:04}.png'
        img = cv.imread(str(d / 'inspection' / name))
        if elk:
            faces[:, :6] -= [100, 210]*3
        assert cv.imwrite(str(target / name), overlay(img, faces))
    for folder in [root / clip, d]:
        s = np.loadtxt(folder / 'coherence.csv', delimiter=',', skiprows=1)
        print(folder, s[:, 2:].mean(axis=0))
shutil.copy(Path(__file__).with_name('video-kddt.html'), root / 'kddt.html')
