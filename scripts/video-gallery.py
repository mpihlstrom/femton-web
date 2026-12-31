"""Offline gallery for fixed and free mesh tracking."""
import csv
import json
from pathlib import Path
import sys

root = Path(sys.argv[1])
width,height,nodes,_,fps,start,duration,crop,*extra = (root/'params.txt').read_text().split()
w,h = int(width),int(height)
luma = int(extra[3]) if len(extra)>3 else 0

with (root/'track.csv').open() as fp:
    rows = list(csv.DictReader(fp))
free = (root/'counts.txt').exists()
if free:
    for row, count in zip(rows, (root/'counts.txt').read_text().split(), strict=True):
        row['nodes'] = int(count)
assert len(rows) == len(list((root/'mesh').glob('*.png')))
(root/'index.html').write_text("""<!doctype html>
<html lang="sv"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Femton · Video Studio</title>
<style>
*{box-sizing:border-box}body{margin:2.5vw;background:#131719;color:#f4f3ec;font:15px system-ui;font-variant-numeric:tabular-nums}
header,nav,footer{display:flex;align-items:center;gap:14px;flex-wrap:wrap}h1{font-size:23px;margin:0 auto 0 0}
a{color:#c4f479}button{background:#242b2e;color:inherit;padding:8px 14px;border:1px solid #495356;border-radius:6px;cursor:pointer}
section{display:grid;grid-template-columns:repeat(3,1fr);margin:18px 0;gap:8px}article{min-width:0}img{width:100%;display:block;margin-top:8px;cursor:zoom-in}
img:fullscreen{object-fit:contain;cursor:zoom-out;background:#111}input{flex:1;min-width:140px;accent-color:#c4f479}
canvas{width:100%;height:100px;cursor:crosshair;margin-top:18px;background:#1a2023}
p,small,footer{color:#bdc5c6}strong{color:#fff}output{min-width:160px}footer{margin-top:20px}
</style>
<header><h1>Femton / Video Studio</h1><span id="population">"""+f"{int(nodes)} noder"+"""</span><span>"""+f"{float(fps):g} fps"+(" · fritt nodantal" if free else f" · färgbevarande {int(extra[0]) if extra else 0}% · ljushetsvikt {luma}%")+"""</span><a href="mesh.mp4">Färgyta</a>
<a href="wire.mp4">Med kanter</a><a href="compare.mp4">Jämförelse</a><a href="track.csv">Mätdata</a></header>
<section><article>Indata · """+f"{w} × {h}"+"""<img id="source" alt="Indata"></article>
<article>Färgyta · """+f"{2*w} × {2*h}"+"""<img id="mesh" alt="Färgyta"></article>
<article>Triangulering<img id="wire" alt="Triangulering"></article></section>
<nav><button id="prev">←</button><button id="next">→</button><output id="time"></output><input id="frame" aria-label="Bildruta" type="range" min="0" value="0">
<a id="download" download>Hämta .qua</a></nav>
<p id="edits"></p>
<canvas id="chart" width="1600" height="140"></canvas>
<footer>RMSE mot aktuell indata <span style="color:#eab592">Föregående mesh</span><span style="color:#8acbfe">Efter rörelse</span><span style="color:#c4f479">Efter optimering</span></footer>
<p>Klicka i diagrammet eller bläddra med piltangenterna. Klicka på en bild för helskärm. Videolänkarna spelar hela sekvensen.</p>
<script>
const rows="""+json.dumps(rows)+""";
const el=id=>document.getElementById(id), slider=el('frame'), chart=el('chart')
slider.max=rows.length-1
const go=k=>{
 slider.value=k
 k=+slider.value
 const key=String(k).padStart(4,'0'),r=rows[k]
 if(r.nodes)el('population').textContent=r.nodes+' noder'
 for(const id of ['source','mesh','wire'])el(id).src=id+'/'+key+'.png'
 el('download').href='qua/'+key+'.qua'
 el('time').value=key+' / '+slider.max+'   ·   '+("""+str(float(start))+"""+k/"""+str(float(fps))+""").toFixed(3)+' s'
 el('edits').textContent='RMSE '+[r.prev_rmse,r.advected_rmse,r.final_rmse].map(x=>(+x).toFixed(2)).join(' → ')+'     ·     '+r.crossings+' kinetiska flippar     ·     '+r.diagonals+' diagonalbyten     ·     '+(r.nodes?'':r.transfers+' nodbyten     ·     ')+r.passes+' pass'
 if(!r.nodes && +r.moved_nodes)el('edits').textContent+=' · '+r.unchanged_moved+' av '+r.moved_nodes+' flyttade noder behöll exakt samma hörnfärger'
 if(+r.extra_nodes)el('edits').textContent+=' · '+r.kept_after_prune+' av '+r.extra_nodes+' tillfälliga noder kvar efter decimering'
 if(r.rgb_rmse)el('edits').textContent+=' · RGB '+Number(r.rgb_rmse).toFixed(2)+' · ljushet '+Number(r.luma_rmse).toFixed(2)
 if(+r.transport_moves)el('edits').textContent+=' · '+r.transport_moves+' kontrastförflyttningar'
 if(+r.correction_flips || +r.transport_flips)el('edits').textContent+=' · '+(+r.correction_flips + +r.transport_flips)+' korrigeringsflippar'
 const c=chart.getContext('2d')
 c.clearRect(0,0,1600,140)
 for(const [name,col] of [['prev_rmse','#eab592'],['advected_rmse','#8acbfe'],['final_rmse','#c4f479']]){
  c.beginPath();c.strokeStyle=col;c.lineWidth=2.8
  rows.forEach((v,i)=>c.lineTo(i*1599/Math.max(1,slider.max),135-v[name]*3.8))
  c.stroke()
 }
 c.fillStyle='white';c.fillRect(k*1599/Math.max(1,slider.max),0,2,140)
}
slider.oninput=()=>go(slider.value)
chart.onclick=e=>go(Math.round(e.offsetX*slider.max/chart.clientWidth))
el('next').onclick=()=>go(+slider.value+1)
el('prev').onclick=()=>go(+slider.value-1)
document.onkeydown=e=>{if(e.target!==slider&&['ArrowLeft','ArrowRight'].includes(e.key))go(+slider.value+(e.key==='ArrowLeft'?-1:1))}
for(const img of document.images)img.onclick=()=>document.fullscreenElement?document.exitFullscreen():img.requestFullscreen()
go(Math.min(96,rows.length-1))
</script></html>""")
