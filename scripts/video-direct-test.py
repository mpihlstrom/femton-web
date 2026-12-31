"""Check the direct normal equations against an independent dense RGB design."""
import csv
from pathlib import Path
import cv2 as cv
import numpy as np


def verify(folder):
    def source(i):
        return cv.imread(str(folder / 'source' / f'{i:04}.png')).astype(float)/255

    a, b = source(1), source(0)
    h, w = a.shape[:2]
    gx = (np.roll(b,-1,axis=1)-np.roll(b,1,axis=1))/2
    gy = (np.roll(b,-1,axis=0)-np.roll(b,1,axis=0))/2
    seen = np.zeros((h,w),int)
    worst = 0
    with (folder/'velocity.csv').open() as stream:
        values = csv.reader(stream)
        next(values)
        for row in values:
            if row[0] != '1':
                break
            v = np.asarray(row,dtype=float)
            p = v[1:7].reshape(3,2)
            x0,y0 = np.floor(p.min(0)).astype(int)
            x1,y1 = np.ceil(p.max(0)).astype(int)
            y,x = np.mgrid[y0:y1,x0:x1]
            inside = np.ones_like(x,dtype=bool)
            for u,t in zip(p,np.roll(p,-1,axis=0)):
                dx,dy = t-u
                side = dx*(y+.5-u[1])-dy*(x+.5-u[0])
                inside &= (side<0) | ((side==0) & (dy<0 or (dy==0 and dx>0)))
            seen[y[inside],x[inside]] += 1
            ridge = .001*(1+inside.sum()/3)
            use = inside & (x>0) & (x<w-1) & (y>0) & (y<h-1)
            x,y = x[use],y[use]
            basis = np.column_stack((x+.5,y+.5,np.ones(len(x)))) @ np.linalg.inv(np.column_stack((p,np.ones(3))))
            gradients = np.stack((gx[y,x],gy[y,x]),axis=2)
            scale = np.sqrt(.003+(gradients**2).sum(axis=(1,2)))
            mat = np.einsum('icd,ij->icjd',gradients/scale[:,None,None],basis).reshape(-1,6)
            design = np.vstack((mat,np.eye(6)*np.sqrt(ridge)))
            rhs = np.r_[((b[y,x]-a[y,x])/scale[:,None]).ravel(),np.zeros(6)]
            fit = np.linalg.lstsq(design,rhs,rcond=None)[0]
            worst = max(worst, np.max(np.abs(fit-v[10:])),abs(np.sum((design@fit-rhs)**2)-v[9]))
    assert np.all(seen==1)
    assert worst<1e-6, worst
    print(folder,'largest absolute error',worst)


for scene in ('smooth','elk'):
    verify(Path('data/direct')/(scene+'-zero'))
