"""One controlled diagonal pass. Keep the outside fit fixed on shared pixels."""
from pathlib import Path
from io import BytesIO
import csv
import subprocess
import sys
import numpy as np
from scipy import sparse
from scipy.sparse.linalg import spsolve
from concurrent.futures import ProcessPoolExecutor

root = Path('data/points')
fields = ['exact', 'raw', 'smooth']
models = ['flat', 'affine', 'center', 'point', 'mean', 'average']
w, h = 256, 192
n = w*h
row = np.dtype([('id','i4'), ('basis','f8',3), ('inside','i4')])


def read_flow(f, frame):
    with (root / (f+'-flat') / 'frames.bin').open('rb') as src:
        src.seek(n*(3 + (frame-1)*19 + 11))
        return np.fromfile(src, 'f', 2*n).reshape(n,2)


def solve(x, y):
    return np.linalg.lstsq(x, y, rcond=1e-11)[0]


def frame_test(frame):
    stream = BytesIO(subprocess.check_output([sys.argv[1], str(w), str(h),
                         str(root / 'reference/qua' / f'{frame:04}.qua')]))
    flow = np.column_stack([read_flow(f, frame) for f in fields]).astype(float)
    def integer():
        return int.from_bytes(stream.read(4), sys.byteorder)

    def face():
        p = np.frombuffer(stream.read(48), 'd').reshape(3,2)
        r = np.frombuffer(stream.read(32*integer()), row)
        ids, basis = r['id'], r['basis']
        weights = basis.sum(axis=1)
        area = weights.sum()
        # Energy explained by the projection. The common integral of |v|²
        # cancels from each comparison on the same quadrilateral.
        rhs = basis.T @ flow[ids]
        total = rhs.sum(axis=0)
        flat = total**2 / area
        affine = 12/area * ((rhs**2).sum(axis=0) - total**2/4)
        hit = ids[r['inside'] == 1]
        y = flow[hit]
        x = np.column_stack([np.ones(len(hit)), hit % w, hit // w])
        x[:,1:] -= x[:1,1:] if len(hit) else 0
        center = y.sum(axis=0)**2 / max(1,len(hit))
        point = ((x @ solve(x,y))**2).sum(axis=0)
        return p, ids, basis, np.array([flat,affine,center,point]), hit

    faces = [face() for _ in range(integer())]
    assert np.array_equal(np.sort(np.concatenate([f[4] for f in faces])), np.arange(n))
    ids = np.concatenate([f[1] for f in faces])
    cols = np.repeat(np.arange(len(faces)), [len(f[1]) for f in faces])
    values = np.vstack([f[2] for f in faces])
    def design(k):
        a = values if k == 3 else values.sum(axis=1,keepdims=True)
        mat = sparse.csr_matrix((a.ravel(), (np.repeat(ids,k),
                   (k*cols[:,None]+np.arange(k)).ravel())), shape=(n,k*len(faces)))
        assert np.allclose(mat.sum(axis=1), 1)
        fit = spsolve((mat.T @ mat).tocsc(), mat.T @ flow)
        assert np.isfinite(fit).all()
        return flow - mat @ fit, fit.reshape(len(faces),k,-1)
    global_fit = [design(1),design(3)]
    def pair(a,b,idx,k):
        m = np.zeros((len(idx),2*k))
        for j,f in enumerate((a,b)):
            m[np.searchsorted(idx,f[1]),j*k:(j+1)*k] = f[2] if k==3 else f[2].sum(axis=1,keepdims=True)
        return m

    candidates = []
    while stream.tell() < len(stream.getbuffer()):
        i,j = integer(),integer()
        a,b = faces[i],faces[j]
        c,d = face(),face()
        idx = np.union1d(a[1],b[1])
        assert np.array_equal(idx,np.union1d(c[1],d[1]))
        assert np.array_equal(np.union1d(a[4],b[4]),np.union1d(c[4],d[4]))
        gains = list(c[3]+d[3]-a[3]-b[3])
        for k,(res,fit) in zip([1,3],global_fit):
            old,new = pair(a,b,idx,k), pair(c,d,idx,k)
            target = res[idx] + old @ np.vstack([fit[i],fit[j]])
            def error(x):
                return ((target - x @ solve(x,target))**2).sum(axis=0)
            gains.append(error(old)-error(new))
        gain = np.array(gains).reshape(len(models),len(fields),2).sum(axis=2)
        area = a[2].sum()+b[2].sum()
        candidates.append((i,j,c[0],d[0],gain-area*.05**2))
    def flip_y(p):
        return p * [1,-1] + [0,h]
    out = {'base':flip_y(np.array([f[0] for f in faces]))}
    rows = []
    for m,model in enumerate(models):
        for k,field in enumerate(fields):
            mesh = out['base'].copy()
            taken = set()
            for i,j,c,d,g in sorted(candidates,key=lambda r:-r[-1][m,k]):
                if g[m,k] <= 1e-9: break
                if i in taken or j in taken: continue
                mesh[i],mesh[j] = flip_y(c),flip_y(d)
                taken.update([i,j])
            out[field+'_'+model] = mesh
            rows.append([frame,field,model,len(candidates),len(taken)//2])
    np.savez_compressed(root / 'fixed' / f'{frame:04}.npz', **out)
    return rows


if __name__ == '__main__':
    (root/'fixed').mkdir(exist_ok=True)
    with ProcessPoolExecutor(5) as pool, (root/'fixed/trials.csv').open('w') as dst:
        writer = csv.writer(dst)
        writer.writerow(['frame','flow','model','pairs','flips'])
        for rows in pool.map(frame_test, range(1,31)):
            writer.writerows(rows)
