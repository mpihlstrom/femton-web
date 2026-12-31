"""Show the paired five-second trial and measure interior short edges."""
from pathlib import Path
import csv
import json
import numpy as np

base = Path('data/video-sequences/yellbighorn')
counts = {}
for mode in ['sensitive','hygiene']:
    d = base/mode
    with (d/'track.csv').open() as f:
        frames = list(csv.DictReader(f))[:150]
    assert len(frames)==150 and (d/'mesh/0149.png').exists()
    with (d/'velocity.csv').open() as f:
        next(f)
        def rows():
            for line in f:
                if int(line.split(',',1)[0])>=150: break
                yield line
        data = np.loadtxt(rows(),delimiter=',',usecols=range(7))
    xy = data[:,1:].reshape(-1,3,2)
    dx,dy = (np.roll(xy,-1,axis=1)-xy).transpose(2,0,1)
    interior = ~(((dx==0)&((xy[:,:,0]==0)|(xy[:,:,0]==480))) |
                 ((dy==0)&((xy[:,:,1]==0)|(xy[:,:,1]==270))))
    keep = interior & ((dx>0)|((dx==0)&(dy>0)))
    counts[mode] = []
    for threshold in [.35,1.]:
        mask = keep & (dx*dx+dy*dy<=threshold**2)
        n = np.bincount(data[:,0].astype(int),weights=mask.sum(axis=1)).astype(int)
        counts[mode].append(n.tolist())
        print(mode,threshold,round(n[1:].mean(),2),n.max(),n[-1])
    print('mean RGB', np.mean([float(r['rgb_rmse']) for r in frames]))
    with (d/'births.csv').open() as f:
        print('hygiene',sum(r['method']=='hygiene' for r in csv.DictReader(f)))
(base/'hygiene'/'index.html').write_text('''<!doctype html><html lang="sv"><head>
<meta charset="utf-8"><title>Femton · Korta kanter</title>
<style>body{background:#121719;color:#eee;font:16px system-ui;margin:2%}b,a{color:#caff80}main,nav{display:flex;align-items:center;gap:12px}section{width:49%}canvas{width:100%}input{accent-color:#caff80}#time{flex:1}button{padding:8px}p{color:#bac9d0}</style></head>
<body><h2><b>Yellbighorn</b> / Känslig tudelning</h2>
<nav><button id="play">Spela</button><button id="prev">←</button><button id="next">→</button><input id="time" type="range" min="0" max="149" value="135"><output></output><label><input id="wire" type="checkbox"> Kanter</label></nav>
<main><section><h3>Ursprunglig körning</h3><canvas width="960" height="540"></canvas><p></p></section>
<section><h3>Med kortkantshygien</h3><canvas width="960" height="540"></canvas><p></p></section></main>
<p>Antal inre kanter i två längdintervall. Den första gränsen styr sammanslagning. Båda körningarna har 1 500 noder. <a href="mesh.mp4">Ny film i 30 fps</a></p>
<script>
const counts='''+json.dumps(counts)+'''
const $=s=>document.querySelector(s),t=$('#time')
let seq=0,timer
async function draw(){
 const id=++seq,n=+t.value
 const images=await Promise.all(['sensitive','hygiene'].map(k=>Promise.all(($('#wire').checked?['mesh','wire']:['mesh']).map(async folder=>{
 const i=new Image();i.src='../'+k+'/'+folder+'/'+String(n).padStart(4,'0')+'.png';await i.decode();return i
 }))))
 if(id!==seq)return
 $('output').textContent=n+' / 149 · '+(n/30).toFixed(3)+' s'
 document.querySelectorAll('section').forEach((el,i)=>{
 const c=el.querySelector('canvas').getContext('2d')
 for(const img of images[i])c.drawImage(img,0,0)
 const m=counts[i?'hygiene':'sensitive']
 el.querySelector('p').textContent=n?m[0][n]+' ≤ 0,35 px   ·   '+m[1][n]+' ≤ 1 px':'Gemensam startmesh'
 })
}
function stop(){clearInterval(timer);timer=null;$('#play').textContent='Spela'}
$('#play').onclick=()=>{if(timer)return stop();if(+t.value===149)t.value=0;$('#play').textContent='Pausa';timer=setInterval(()=>{t.value++;draw();if(+t.value===149)stop()},80)}
$('#prev').onclick=()=>{stop();t.value--;draw()}
$('#next').onclick=()=>{stop();t.value++;draw()}
t.oninput=()=>{stop();draw()};$('#wire').onchange=draw;draw()
</script></body></html>''')
