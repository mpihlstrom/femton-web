"""Measure color inside the stationary layer, away from antialiased boundaries."""
import csv
from pathlib import Path
import numpy as np
import cv2 as cv

root=Path('data/crack')
def check(name, step):
    d=root/name
    t=np.fromfile(d/f'field/{step:04}.bin','<f4').reshape(-1,3,4)
    velocity=t[:,:,2:]
    eq=(velocity==0).all(axis=(1,2))
    xy=t[eq,:,:2]*2
    mask=np.zeros((512,512),'u1')
    for face in xy:
        x0,y0=np.maximum(0,np.floor(face.min(axis=0)).astype(int))
        x1,y1=np.minimum(512,np.ceil(face.max(axis=0)).astype(int))
        x,y=np.meshgrid(np.arange(x0,x1)+.5,np.arange(y0,y1)+.5)
        inside=np.ones(x.shape,bool)
        for (u,v),(s,r) in zip(face,np.roll(face,-1,axis=0)):
            inside &= (s-u)*(y-v) <= (r-v)*(x-u)
        mask[y0:y1,x0:x1][inside]=1
    im=cv.imread(str(d/f'frames/{step:04}.png')).astype(float)
    yellow=np.max(abs(im-[99,217,250]),axis=2)<=2
    interior=cv.erode(mask,np.ones((3,3),'u1')).astype(bool)
    outside=~cv.dilate(mask,np.ones((3,3),'u1')).astype(bool)
    interior[:257]=False
    outside[:257]=False
    return [name,step,int(interior.sum()),int((yellow&interior).sum()),int((yellow&outside).sum())]

with (root/'roof.csv').open('w') as stream:
    writer=csv.writer(stream)
    writer.writerow(['mode','step','inside','roof_inside','roof_outside'])
    for suffix in ['', 'fine']:
        for name in ['tdirect','tsector','tcarry','tflow']:
            for step in [12,24,48]:
                row=check(name+suffix,step)
                writer.writerow(row)
                if step==48: print(row)
