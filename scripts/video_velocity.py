"""Export temporal contours as a diagnostic layer on the actual mesh."""
import csv
from itertools import groupby
import cv2 as cv
import numpy as np


def attributes(root):
    with (root / 'velocity.csv').open() as stream:
        rows = csv.reader(stream)
        next(rows)
        for frame, group in groupby(rows, lambda r: int(r[0])):
            yield frame, np.asarray([r[1:7] + (r[10:16] if len(r) >= 16 else r[7:9]) for r in group], dtype=float)


def jumps(faces):
    pending = {}
    for ax, ay, bx, by, cx, cy, *velocity in faces:
        va, vb, vc = np.reshape(velocity * 3 if len(velocity) == 2 else velocity, (3, 2))
        a, b, c = (ax, ay), (bx, by), (cx, cy)
        for p, q, u, v in ((a, b, va, vb), (b, c, vb, vc), (c, a, vc, va)):
            other = pending.pop((q, p), None)
            if other is None:
                pending[p, q] = (u, v)
            else:
                # Reverse the twin and integrate the squared linear jump along the edge.
                x, y = u - other[1], v - other[0]
                yield p, q, np.sqrt((x @ x + x @ y + y @ y) / 3)


def overlay(frame, faces):
    layer = np.zeros(frame.shape[:2], dtype=np.uint8)
    for p, q, strength in sorted(jumps(faces), key=lambda e: e[2]):
        if strength < .1:
            continue
        cv.line(layer, tuple(np.rint(np.multiply(p, 32)).astype(int)),
                tuple(np.rint(np.multiply(q, 32)).astype(int)),
                min(255, round(128 * strength)), 2, cv.LINE_AA, 4)
    alpha = layer[:, :, None].astype(np.float32) / 255
    return (frame * (1 - alpha) + alpha * np.float32([53, 142, 255])).astype(np.uint8)


def coverage(frame,e):
    angle = np.deg2rad(np.arange(360))
    normal = np.column_stack((np.cos(angle), np.sin(angle)))
    # Synthetic generator uses integer indices. Image coordinates put the
    # centers of those pixels at i + 0.5, j + 0.5.
    center = np.array([78.5+3*frame,96.5])
    d = e[:,2:4]-e[:,:2]
    length = np.hypot(*d.T)
    near = abs(np.hypot(*(e[:,:2]-center).T)-45) <= length+2
    e,d,length = e[near], d[near],length[near]
    tangent = d / length[:,None]
    x,y = (45*normal[:,None,:]+center-e[:,:2]).transpose(2,0,1)
    along = np.clip(x*tangent[:,0]+y*tangent[:,1],0,length)
    dist2 = (x-along*tangent[:,0])**2 + (y-along*tangent[:,1])**2
    mask = (dist2<=4) & (abs(normal @ tangent.T)<=np.sin(np.deg2rad(20)))
    return mask.any(axis=1)
