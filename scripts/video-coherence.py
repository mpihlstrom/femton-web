"""Measure changes in RGB residual along consistent tracks on rendered meshes.
Run before removing frames.bin. For the noise benchmark use --circle.
"""
import csv
import sys
import subprocess as sp
from pathlib import Path
import cv2 as cv
import numpy as np

cv.setNumThreads(1)


def measure(root, circle=False):
    params = (root / 'params.txt').read_text().split()
    w, h = map(int, params[:2])
    if params[9] != '7':
        raise ValueError('Motion contours required for bidirectional observations')
    count = len(list((root / 'source').glob('*.png')))
    assert count == len(list((root / 'qua').glob('*.qua')))
    renderer = Path('.wasm-build/fit/video-render').resolve()
    y, x = np.indices((h, w), dtype='f')
    grid = np.stack((x, y), axis=-1)
    results = []
    preview = root / 'inspection'
    preview.mkdir(exist_ok=True)
    # Compare different motion estimators on exactly the same evaluation tracks.
    inputs = root / 'evaluation.bin'
    if not inputs.exists():
        inputs = root / 'frames.bin'
    with inputs.open('rb') as binary, sp.Popen(
            [str(renderer), str(count)], cwd=root, stdout=sp.PIPE) as proc:
        for i in range(count):
            rgb = np.fromfile(binary, 'u1', h*w*3).reshape(h, w, 3)
            n = int.from_bytes(proc.stdout.read(4), 'little')
            proc.stdout.read(n * 4)
            render = np.frombuffer(proc.stdout.read(h*w*48), 'u1').reshape(4*h, 4*w, 3)
            pixels = cv.resize(render, (w, h), interpolation=cv.INTER_AREA)[::-1].astype('f')
            residual = pixels - rgb
            if circle or 120 <= i <= 180:
                img = cv.resize(render, (2*w, 2*h), interpolation=cv.INTER_AREA)
                if not circle:
                    img = img[420:700, 200:640]
                cv.imwrite(str(preview / f'{i:04}.png'), img[:, :, ::-1])
            if i:
                forward, back = np.fromfile(binary, 'f', 4*h*w).reshape(2, h, w, 2)
                uv = grid - back
                valid = np.sum((cv.remap(forward, uv, None, cv.INTER_LINEAR) - back)**2, axis=2) <= 1
                if circle:
                    # Independent analytic correspondence, excluding newly revealed background.
                    inside = (x - 78 - 3*i)**2 + (h - 1 - y - 96)**2 < 45**2
                    valid = inside | ((x - 78 - 3*(i-1))**2 + (h - 1 - y - 96)**2 >= 45**2)
                    uv = grid.copy()
                    uv[:, :, 0] -= 3 * inside
                valid &= ((uv >= 0) & (uv < [w-1, h-1])).all(axis=2)
                change = residual - cv.remap(prev, uv, None, cv.INTER_LINEAR)
                def rms(a):
                    return float(np.sqrt(np.mean(a*a))) if a.size else float('nan')
                results.append([i, valid.mean(), rms(residual), rms(change[valid])])
            prev = residual
        if proc.wait():
            raise RuntimeError('invalid mesh')
    with (root / 'coherence.csv').open('w') as stream:
        writer = csv.writer(stream)
        writer.writerow(['frame','coverage','rgb_rmse','change_rmse'])
        writer.writerows(results)
    print(root, np.nanmean(results, axis=0)[1:])


if __name__ == '__main__':
    for folder in sys.argv[1:]:
        if folder != '--circle':
            measure(Path(folder), '--circle' in sys.argv)
