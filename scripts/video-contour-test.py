"""Generate and score the moving-noise experiment described in video-fit.md."""
from pathlib import Path
import sys
import cv2 as cv
import numpy as np
from video_velocity import attributes, jumps


def generate(root):
    (root / 'source').mkdir(parents=True)
    (root / 'qua').mkdir()
    (root / 'params.txt').write_text('256 192 320 0 30 0 1 full 0 7 0 0 1 0\n')
    a, b = np.random.default_rng(128).integers(0, 256, (2, 192, 256), dtype='uint8')
    y, x = np.indices(a.shape)
    for i in range(31):
        inside = (x - 78 - i * 3)**2 + (y - 96)**2 < 45**2
        image = np.where(inside, np.roll(b, i * 3, axis=1), a)
        assert cv.imwrite(str(root / f'source/{i:04}.png'), image)


def score(root):
    angles = np.arange(360) * np.pi / 180
    radial = np.column_stack((np.cos(angles), np.sin(angles)))
    coverage = []
    for frame, faces in attributes(root):
        assert frame == len(coverage) + 1
        edges = np.array([[*a, *b, v] for a, b, v in jumps(faces)])
        delta = edges[:, 2:4] - edges[:, :2]
        length = np.linalg.norm(delta, axis=1)
        tangent = delta / length[:, None]
        # The generator indexes pixels from zero. Mesh vertices use pixel boundaries.
        circle = [78.5 + 3 * frame, 96.5] + 45 * radial
        diff = circle[:, None, :] - edges[:, :2]
        along = (diff * tangent).sum(axis=2).clip(0, length)
        dist = np.linalg.norm(diff - tangent * along[:, :, None], axis=2)
        aligned = abs(radial @ tangent.T) <= np.sin(np.deg2rad(20))
        match = (dist <= 2) & aligned
        strong = match & (edges[:, 4] > .75)
        coverage.append([match.any(axis=1), strong.any(axis=1)])
    assert len(coverage) == 30
    coverage = np.asarray(coverage)
    print(root, 'coverage / persistent coverage (all, jump > 0.75 px/frame)',
          coverage.mean(axis=(0, 2)), (coverage[:-1] & coverage[1:]).mean(axis=(0, 2)))


if __name__ == '__main__':
    if sys.argv[1] == '--generate':
        generate(Path(sys.argv[2]))
    else:
        for folder in sys.argv[1:]:
            score(Path(folder))
