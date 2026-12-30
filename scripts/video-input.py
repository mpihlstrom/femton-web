"""Pack top-down RGB frames and forward optical flow in mesh coordinates."""
import sys
from pathlib import Path
import cv2 as cv
import numpy as np

root = Path(sys.argv[1])
width,height,nodes,_,fps,start,duration,crop,*extra = (root/'params.txt').read_text().split()
w,h = int(width),int(height)

cv.setNumThreads(5)
flow = cv.DISOpticalFlow_create(cv.DISOPTICAL_FLOW_PRESET_MEDIUM)
reverse = cv.DISOpticalFlow_create(cv.DISOPTICAL_FLOW_PRESET_MEDIUM) if extra[1:2] == ["7"] else None
smooth = '--raw' not in sys.argv
previous = None
with (root/'frames.bin').open('wb') as out:
    for path in sorted((root/'source').glob('*.png'), key=lambda p:int(p.stem)):
        frame = cv.imread(str(path))
        assert frame.shape == (h, w, 3)
        gray = cv.cvtColor(frame, cv.COLOR_BGR2GRAY)
        frame[::-1, :, ::-1].copy().tofile(out)
        if previous is not None:
            v = flow.calc(previous, gray, None)
            if smooth: v = cv.GaussianBlur(v, (9, 9), 2)
            v[:, :, 1] *= -1
            v[::-1].copy().tofile(out)
            if reverse is not None:
                # Forward-oriented velocity at target pixels, including disocclusions.
                back = reverse.calc(gray, previous, None)
                if smooth: back = cv.GaussianBlur(back, (9, 9), 2)
                back[:, :, 0] *= -1
                back[::-1].copy().tofile(out)
        previous = gray
