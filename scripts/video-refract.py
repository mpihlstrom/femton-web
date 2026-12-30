"""Generate a local inspection page for matching baseline, flow and forecast runs."""
from pathlib import Path
import csv
import json
import os
import sys


def rows(path):
    with path.open() as fp:
        return list(csv.DictReader(fp))


output = Path(sys.argv[1])
runs = []
for name in sys.argv[2:]:
    root = Path(name)
    track = rows(root/'track.csv')
    params = (root/'params.txt').read_text().split()
    if not runs:
        reference = root
        settings = params[:9]
    elif settings != params[:9] or len(track) != len(runs[0]['errors']):
        raise ValueError('Different clip or settings')
    for i in range(len(track)):
        file = f'source/{i:04d}.png'
        if root != reference and (root/file).read_bytes() != (reference/file).read_bytes():
            raise ValueError(file)
    if (root/'initial.qua').read_bytes() != (reference/'initial.qua').read_bytes():
        raise ValueError('Different initial mesh')
    points = [[] for _ in track]
    for event in rows(root/'births.csv'):
        if event.get('method') != 'flow':
            continue
        coords = [float(event[key]) for key in ('x','y','dest_x','dest_y')]
        gain = float(event['actual_gain']) if event['actual_gain'] else None
        points[int(event['frame'])].append([*coords,gain])
    errors = [float(r['final_rmse']) for r in track]
    runs.append(dict(dir=Path(os.path.relpath(root, output.parent)).as_posix(), points=points,
                     errors=errors, mean=sum(errors[1:]) / (len(errors)-1),
                     count=sum(int(r['transfers']) for r in track)))

if len(runs) != 3:
    raise ValueError('Expected three runs')
width,height,nodes,_,fps,start = settings[:6]
config = dict(w=int(width),h=int(height),fps=float(fps),start=float(start),runs=runs)
output.write_text("""<!doctype html>
<html lang="sv"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Femton · Refract före rörelse</title>
<style>
body{background:#121618;color:#ebeef0;font:15px system-ui;margin:2.4vw;font-variant-numeric:tabular-nums}
main{display:grid;grid-template-columns:repeat(3,1fr);gap:10px}canvas{width:100%;margin:12px 0;cursor:zoom-in}
canvas:fullscreen{object-fit:contain;background:#101315}article{min-width:0}header,nav{display:flex;align-items:center;gap:14px;flex-wrap:wrap}
a,input{color:#c4f479;accent-color:#c4f479}input[type=range]{flex:1}
h1{font-size:21px}p{color:#b9c3c6;line-height:1.55}button,select{background:#293031;border:1px solid #525b60;color:white;padding:8px;border-radius:6px}
nav{margin:12px 0}article p{margin:6px 0}b{color:#63eaff}em{color:#ff9978;font-style:normal}
</style>
<header><h1>Femton / Refract före rörelse</h1>
<select id="layer"><option value="mesh">Färgyta</option><option value="wire">Triangulering</option><option value="source">Källbild</option></select>
<label><input type="checkbox" checked id="marks"> Visa tidiga delningar</label>
<label><input type="checkbox" id="before"> Föregående ruta</label></header>
<nav><button id="prev">←</button><button id="next">→</button><input id="frame" aria-label="Bildruta" type="range" min="1" value="1"><output></output></nav>
<main></main>
<p>Ringen visar noden vid delningen i föregående ruta. Strecket slutar där den hamnade efter transporten, före färgoptimeringen.
<b>Blått</b> betyder att den nya positionen passade bilden bättre än en rak kant, <em>orange</em> att den passade sämre eller lika bra.
Vitt betyder att jämförelsen skulle ge en ogiltig triangel. Klicka på en bild för helskärm.</p>
<p>Andelarna under bilderna gäller alla mätbara tidiga delningar. Medelfelet gäller de färdiga rutorna efter den gemensamma startrutan.
Länkarna över bilderna öppnar varje körnings galleri.</p>
<script>
const {w,h,fps,start,runs}="""+json.dumps(config).replace('<',r'\u003c')+"""
const el=id=>document.getElementById(id),slider=el('frame')
slider.max=runs[0].errors.length-1
runs.forEach((r,j)=>{
 const article=document.createElement('article')
 article.innerHTML='<a></a><canvas></canvas><span></span><p></p>'
 document.querySelector('main').append(article)
 const link=article.querySelector('a')
 link.href=r.dir+'/index.html'
 link.textContent=['Referens','Flöde','Flöde + bild'][j]+' ↗'
 const all=r.points.flat(),tested=all.filter(p=>p[4]!==null)
 article.querySelector('p').textContent='Medel-RMSE '+r.mean.toFixed(2)+' · '+all.length+' tidiga av '+r.count+' delningar'+(all.length?' · '+tested.filter(p=>p[4]>0).length+' av '+tested.length+' mätbara förbättrade passningen':'')
 r.canvas=article.querySelector('canvas')
 r.canvas.onclick=()=>document.fullscreenElement?document.exitFullscreen():r.canvas.requestFullscreen()
 r.label=article.querySelector('span')
})
let ticket=0
function show(i){
 slider.value=i
 i=+slider.value
 const id=++ticket, k=i-Number(el('before').checked)
 document.querySelector('output').value=k+' / '+slider.max+' · '+(start+k/fps).toFixed(3)+' s'
 for(const r of runs){
  const img=new Image()
  img.onload=()=>{
   if(id!==ticket)return
   r.label.textContent='RMSE '+r.errors[k].toFixed(2)+' · '+r.points[i].length+' tidiga delningar'
   r.canvas.width=w*2;r.canvas.height=h*2
   const c=r.canvas.getContext('2d')
   c.scale(2,2)
   c.drawImage(img,0,0,w,h)
   if(el('marks').checked)for(const [x,y,a,b,gain] of r.points[i]){
    c.beginPath();c.arc(x,y,Math.max(w,h)/94,0,2*Math.PI);c.moveTo(x,y);c.lineTo(a,b)
    c.strokeStyle='#14191b';c.lineWidth=w/115;c.stroke()
    c.strokeStyle=gain===null?'white':gain>0?'#63eaff':'#ff9978';c.lineWidth=w/230;c.stroke()
   }
  }
  img.src=r.dir+'/'+el('layer').value+'/'+String(k).padStart(4,'0')+'.png'
 }
}
slider.oninput=el('marks').onchange=el('layer').onchange=el('before').onchange=()=>show(+slider.value)
el('next').onclick=()=>show(+slider.value+1)
el('prev').onclick=()=>show(+slider.value-1)
document.onkeydown=e=>{if(e.target!==slider&&e.target!==el('layer')&&['ArrowLeft','ArrowRight'].includes(e.key))show(+slider.value+(e.key==='ArrowRight'?1:-1))}
show(Math.max(1,Math.floor(slider.max/2)))
</script></html>""")
