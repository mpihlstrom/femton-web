"""Generate data/light.html from the two fixed Video Studio experiments."""
import csv
import json
from pathlib import Path
from statistics import mean

root = Path('data')
clips = {}
for clip, names in [('Yellelk', ['0','0.75','f0.75','u0.75','f0','u0','g0','g','0.5','f0.5']),
                    ('Yellbighorn', ['horn0','hornm','hornf','hornu','hornf0','hornu0','horng0','horng'])]:
    runs = []
    for name in names:
        folder = root / ('light-' + name)
        params = (folder/'params.txt').read_text().split()
        w,h,n,_,fps,start,_,_,_,_,_,weight,flip,step = params
        with (folder/'track.csv').open() as fp:
            rows = list(csv.DictReader(fp))
        if not runs:
            reference = folder
        assert (folder/'initial.qua').read_bytes() == (reference/'initial.qua').read_bytes()
        assert len(rows) == 45
        for i in range(len(rows)):
            path = f'source/{i:04d}.png'
            assert (folder/path).read_bytes() == (reference/path).read_bytes()
            assert (folder/f'qua/{i:04d}.qua').exists()
            assert (folder/f'mesh/{i:04d}.png').exists()
        vectors = [[] for _ in rows]
        if step == '2':
            with (folder/'transport.csv').open() as fp:
                for r in csv.DictReader(fp):
                    if int(r['accepted']):
                        vectors[int(r['frame'])].append([float(r[k]) for k in ('x','y','dx','dy')])
        name = 'RGB' if weight == '0' else f'{weight} % ljushet'
        if flip == '1':
            name += ' + flippar'
        name += ['', ' + gradient', ' + transport'][int(step)]
        errors = [[float(r[k]) for k in ('rgb_rmse','luma_rmse')] for r in rows]
        runs.append(dict(dir=folder.name, name=name, errors=errors,
                         avg=[mean(a) for a in zip(*errors[1:])], vectors=vectors,
                         flips=sum(int(r.get('correction_flips',0))+int(r.get('transport_flips',0)) for r in rows)))
    clips[clip] = dict(w=int(w),h=int(h),start=float(start),fps=float(fps),runs=runs)

(root/'light.html').write_text("""<!doctype html>
<html lang="sv"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Femton · Ljushet och rörelse</title>
<style>
body{background:#121618;color:#ebeef0;font:14px system-ui;margin:2.4vw;font-variant-numeric:tabular-nums}
main{display:grid;grid-template-columns:repeat(4,1fr);gap:10px}canvas{width:100%;margin:12px 0;cursor:zoom-in;display:block}
canvas:fullscreen{object-fit:contain;background:#101315}article{min-width:0}header,nav{display:flex;align-items:center;gap:14px;flex-wrap:wrap}
a,input{color:#c4f479;accent-color:#c4f479}input[type=range]{flex:1}
h1{font-size:21px}p{color:#b9c3c6;line-height:1.55}button,select{background:#293031;border:1px solid #525b60;color:white;padding:7px;border-radius:6px;cursor:pointer;max-width:100%}
nav{margin:14px 0 24px}b{color:#63eaff}table{border-collapse:collapse;width:100%;max-width:850px}th,td{text-align:right;border-bottom:1px solid #323739;padding:5px}th:first-child,td:first-child{text-align:left}
@media(max-width:850px){main{grid-template-columns:repeat(2,1fr)}}
</style>
<header><h1>Femton / Ljushet och rörelse</h1>
<select id="clip" aria-label="Klipp"><option>Yellelk</option><option>Yellbighorn</option></select>
<label><input id="detail" type="checkbox"> Hjortens bakparti</label>
<label><input id="wire" type="checkbox"> Kanter</label>
<label><input id="marks" type="checkbox"> Transportvektorer × 6</label></header>
<nav><button id="prev">←</button><button id="next">→</button><input id="frame" aria-label="Bildruta" type="range" min="0" max="44" value="22"><output></output></nav>
<main></main>
<p>Välj körning ovanför varje bild. Klicka på bilden för helskärm. Värdena under bilderna gäller aktuell ruta.
<b>Blå streck</b> visar godkända transportsteg före färgoptimering, från startpunkten ut till en sex gånger förstorad förflyttning.</p>
<h2>Medelvärden för 44 steg</h2>
<p>Den gemensamma första bilden ingår inte. Flippar räknas under korrigering, inklusive extrasteget.
Klicka på ett namn för att öppna körningens galleri.</p>
<table><thead><tr><th>Variant</th><th>RGB-RMSE</th><th>Ljushets-RMSE</th><th>Flippar totalt</th></tr></thead><tbody></tbody></table>
<script>
const clips="""+json.dumps(clips)+"""
const el=id=>document.getElementById(id),slider=el('frame')
let ticket=0
function setup(){
 const {runs}=clips[el('clip').value]
 el('detail').disabled=el('clip').value!=='Yellelk'
 document.querySelector('main').replaceChildren()
 for(const n of [-1,0,6,5]){
  const panel=document.createElement('article')
  panel.innerHTML='<select aria-label="Variant"></select><canvas></canvas><span></span>'
  const sel=panel.querySelector('select')
  sel.add(new Option('Källbild',-1))
  runs.forEach((r,j)=>sel.add(new Option(r.name,j)))
  sel.value=n;sel.onchange=()=>go(+slider.value)
  const c=panel.querySelector('canvas')
  c.onclick=()=>document.fullscreenElement?document.exitFullscreen():c.requestFullscreen()
  document.querySelector('main').append(panel)
 }
 document.querySelector('tbody').innerHTML=runs.map(r=>'<tr><td><a href="'+r.dir+'/index.html">'+r.name+'</a></td><td>'+r.avg[0].toFixed(3)+'</td><td>'+r.avg[1].toFixed(3)+'</td><td>'+r.flips+'</td></tr>').join('')
 go(+slider.value)
}
function go(i){
 slider.value=i;i=+slider.value
 const {runs,w,h,start,fps}=clips[el('clip').value]
 const id=++ticket,zoom=el('detail').checked&&!el('detail').disabled
 const keys=[6,35,59,65,84,94,103,113,119,127],j=Math.floor(i/5)
 const center=keys[j]+(keys[j+1]-keys[j])*(i-5*j)/(j===8?4:5)
 const [x,y,a,b]=zoom?[Math.max(0,Math.round(center)-55),211,128,128]:[0,0,w,h]
 document.querySelector('output').value=i+' / 44 · '+(start+i/fps).toFixed(3)+' s'
 for(const panel of document.querySelectorAll('article')){
  const index=+panel.querySelector('select').value,run=runs[Math.max(0,index)]
  const img=new Image()
  img.onload=()=>{
   if(id!==ticket)return
   const c=panel.querySelector('canvas'),s=img.width/w
   c.width=1024;c.height=Math.round(1024*b/a)
   const ctx=c.getContext('2d')
   ctx.drawImage(img,x*s,y*s,a*s,b*s,0,0,c.width,c.height)
   panel.querySelector('span').textContent=index<0?'':('RGB '+run.errors[i][0].toFixed(2)+' · ljushet '+run.errors[i][1].toFixed(2))
   if(index>=0&&el('marks').checked)for(const [u,v,dx,dy] of run.vectors[i]){
    const X=(u-x)*1024/a,Y=(v-y)*1024/a
    ctx.beginPath();ctx.moveTo(X,Y);ctx.lineTo(X+6*dx*1024/a,Y+6*dy*1024/a)
    ctx.strokeStyle='#101517';ctx.lineWidth=7;ctx.stroke()
    ctx.strokeStyle='#63eaff';ctx.lineWidth=3.5;ctx.stroke()
    ctx.fillStyle='#63eaff';ctx.beginPath();ctx.arc(X,Y,4,0,Math.PI*2);ctx.fill()
   }
  }
  img.src=run.dir+'/'+(index<0?'source':el('wire').checked?'wire':'mesh')+'/'+String(i).padStart(4,'0')+'.png'
 }
}
el('clip').onchange=setup
slider.oninput=el('detail').onchange=el('wire').onchange=el('marks').onchange=()=>go(+slider.value)
el('next').onclick=()=>go(+slider.value+1)
el('prev').onclick=()=>go(+slider.value-1)
document.onkeydown=e=>{if(e.target!==slider&&e.target.tagName!=='SELECT'&&['ArrowLeft','ArrowRight'].includes(e.key))go(+slider.value+(e.key==='ArrowRight'?1:-1))}
setup()
</script></html>""")
