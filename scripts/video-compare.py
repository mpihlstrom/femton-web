"""Write a linked local HTML comparison for two runs with identical source frames."""
import csv
import json
import os
from pathlib import Path
import sys

import cv2 as cv
import numpy as np


def read_csv(path):
    with path.open() as fp:
        return list(csv.DictReader(fp))


left, right, output = map(Path, sys.argv[1:])
runs = []
for root in (left, right):
    width, height, nodes, _, fps, start, *_ = (root / 'params.txt').read_text().split()
    track = read_csv(root / 'track.csv')
    points = [[] for _ in track]
    for event in read_csv(root / 'births.csv'):
        points[int(event['frame'])].append([float(event[k]) for k in ('x','y','dest_x','dest_y','jump_rgb','angle_deg')])
    runs.append(dict(dir=Path(os.path.relpath(root, output.parent)).as_posix(), points=points,
                     label=root.name, rmse=np.mean([float(r['final_rmse']) for r in track])))
if len(runs[0]['points']) != len(runs[1]['points']):
    raise ValueError('Different clip lengths')

# Independent check against edges in sampled luminance, with no mesh attributes.
for i in range(len(track)):
    name = f'source/{i:04d}.png'
    if (left/name).read_bytes() != (right/name).read_bytes():
        raise ValueError(f'Source mismatch at {i}')
    gray = cv.imread(str(left/name), cv.IMREAD_GRAYSCALE)
    edges = cv.Canny(cv.GaussianBlur(gray,(5,5),1),50,100)
    dist = cv.distanceTransform(255-edges,cv.DIST_L2,5)
    for run in runs:
        for pt in run['points'][i]:
            pt.append(float(dist[int(pt[1]),int(pt[0])]))

for run in runs:
    all_pts = np.array([p for frame in run['points'] for p in frame])
    run['total'] = len(all_pts)
    if len(all_pts):
        run['jump'], run['angle'] = all_pts.mean(axis=0)[4:6]
        run['near'] = np.mean(all_pts[:,6] <= 2)*100
    print({k:v for k,v in run.items() if k != 'points'})

config = dict(w=int(width),h=int(height),start=float(start),fps=float(fps),runs=runs)
output.write_text("""<!doctype html>
<html lang="sv"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Femton · Jämför delningar</title>
<style>
body{background:#121618;color:#f2f4f4;font:15px system-ui;max-width:1260px;margin:2vh auto;padding:0 2vw}
main{display:grid;grid-template-columns:1fr 1fr;gap:14px}article{min-width:0}h1{font-size:22px}
canvas{display:block;width:100%;margin:12px 0}header,nav{display:flex;align-items:center;gap:14px;flex-wrap:wrap}
a,input{color:#c4f479;accent-color:#c4f479}input[type=range]{flex:1}
button,select{background:#292f31;color:white;border:1px solid #525b60;border-radius:6px;padding:8px;cursor:pointer}
p{color:#b9c3c6;line-height:1.55}small{color:#ffcc52}
</style>
<header><h1>Femton / Jämför delningar</h1>
<select id="layer"><option value="source">Källbild</option><option value="mesh">Färgyta</option><option value="wire">Triangulering</option></select>
<label><input type="checkbox" checked id="marks"> Visa delningar</label></header>
<nav><button id="prev">←</button><button id="next">→</button><input id="frame" aria-label="Bildruta" type="range" min="0" value="0"><output></output></nav>
<main></main>
<p>Ringen visar kantens mittpunkt vid delning. Strecket visar nodens första förflyttning. Siffrorna under varje bild gäller hela klippet.
Närhet till en bildkant mäts inom två samplingspixlar från en Canny-kant i den utjämnade gråskalebilden. Även bakgrundens kanter räknas.</p>
<script>
const {w,h,start,fps,runs}="""+json.dumps(config).replace('<',r'\u003c')+"""
const el=id=>document.getElementById(id),slider=el('frame')
slider.max=runs[0].points.length-1
for(const r of runs){
 const article=document.createElement('article')
 article.innerHTML='<a target="_blank"></a> · <small></small><canvas></canvas><p></p>'
 document.querySelector('main').append(article)
 const link=article.querySelector('a')
 link.href=r.dir+'/index.html'
 link.textContent=r.label+' ↗'
 article.querySelector('p').textContent=r.total+' delningar · RMSE '+r.rmse.toFixed(2)+(r.total?' · '+r.near.toFixed(1)+' % nära bildkant · RGB-språng '+r.jump.toFixed(1)+' · normalvinkel '+r.angle.toFixed(1)+'°':'')
 r.canvas=article.querySelector('canvas')
 r.label=article.querySelector('small')
}
let tick=0
function show(i){
 slider.value=i
 i=+slider.value
 const id=++tick
 document.querySelector('output').value=i+' / '+slider.max+' · '+(start+i/fps).toFixed(3)+' s'
 for(const r of runs){
  const img=new Image()
  img.onload=()=>{
   if(id!==tick)return
   r.label.textContent=r.points[i].length+' delningar i rutan'
   r.canvas.width=w*2;r.canvas.height=h*2
   const c=r.canvas.getContext('2d')
   c.scale(2,2)
   c.drawImage(img,0,0,w,h)
   if(el('marks').checked)for(const [x,y,a,b] of r.points[i]){
    c.beginPath();c.arc(x,y,Math.max(w,h)/80,0,2*Math.PI);c.moveTo(x,y);c.lineTo(a,b)
    c.strokeStyle='#161a1c';c.lineWidth=w/110;c.stroke()
    c.strokeStyle='#ffcc52';c.lineWidth=w/210;c.stroke()
   }
  }
  img.src=r.dir+'/'+el('layer').value+'/'+String(i).padStart(4,'0')+'.png'
 }
}
slider.oninput=el('marks').onchange=el('layer').onchange=()=>show(+slider.value)
el('next').onclick=()=>show(+slider.value+1)
el('prev').onclick=()=>show(+slider.value-1)
document.onkeydown=e=>{if(e.target!==slider&&e.target!==el('layer')&&['ArrowLeft','ArrowRight'].includes(e.key))show(+slider.value+(e.key==='ArrowRight'?1:-1))}
show(Math.max(1,Math.floor(slider.max/2)))
</script></html>""")
