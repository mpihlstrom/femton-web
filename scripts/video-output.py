"""Generate mesh-only and inspection PNGs and silent clips."""
import sys
import subprocess as sp
from pathlib import Path
import cv2 as cv
import numpy as np
from video_velocity import attributes, overlay

cv.setNumThreads(3)
root = Path(sys.argv[1]).resolve()
width,height,nodes,_,fps,start,duration,crop,*extra = (root/'params.txt').read_text().split()
w,h = int(width),int(height)

for name in ['mesh','wire']:
    (root/name).mkdir(exist_ok=True)
motion = extra[1:2] == ['7']
if motion:
    (root/'motion').mkdir(exist_ok=True)
    records = attributes(root)
count = len(list((root/'source').glob('*.png')))
assert count == len(list((root/'qua').glob('*.qua'))) > 0
with sp.Popen([str(Path('.wasm-build/fit/video-render').resolve()),str(count)] + (["counts.txt"] if (root/"counts.txt").exists() else []),cwd=root,stdout=sp.PIPE) as proc:
    for i in range(count):
        size = int.from_bytes(proc.stdout.read(4),'little')
        pts = np.frombuffer(proc.stdout.read(4*size),np.float32).reshape(-1,3,2)
        rgb = np.frombuffer(proc.stdout.read(4*w*4*h*3),np.uint8).reshape(4*h,4*w,3)
        frame = cv.cvtColor(cv.resize(rgb,(2*w,2*h),interpolation=cv.INTER_AREA),cv.COLOR_RGB2BGR)
        if motion:
            annotated = frame
            if i:
                index, faces = next(records)
                if i != index:
                    raise ValueError('velocity frame mismatch')
                annotated = overlay(frame, faces)
            assert cv.imwrite(str(root/'motion'/f'{i:04d}.png'),annotated,[cv.IMWRITE_PNG_COMPRESSION,1])
        lines = np.zeros((2*h,2*w),np.uint8)
        cv.polylines(lines, np.rint(pts*.5).astype(np.int32),True,255,1,cv.LINE_AA)
        alpha = (lines.astype(np.float32)*(.64/255))[:,:,None]
        wire = (frame*(1-alpha)+alpha*np.float32([204,250,152])).astype(np.uint8)
        for name,img in [('mesh',frame),('wire',wire)]:
            assert cv.imwrite(str(root/name/f'{i:04d}.png'),img,[cv.IMWRITE_PNG_COMPRESSION,1])
    assert proc.wait()==0

def video(args, name):
    print("Encoding",name)
    sp.run(['ffmpeg','-loglevel','error','-y',*args,'-an','-vcodec','libx264','-threads','6','-preset','fast',
            '-crf','15','-pix_fmt','yuv420p','-movflags','+faststart',name+'.mp4'],cwd=root,check=True)
inputs = lambda s: ['-framerate',fps,'-i',s+'/%04d.png']
video(inputs('mesh'),'mesh')
video(inputs('wire'),'wire')
video(inputs('source')+inputs('mesh')+inputs('wire')+['-filter_complex',
      f'[1:v]scale={w}:{h}[m];[2:v]scale={w}:{h}[w];[0:v][m][w]hstack=inputs=3'],'compare')
