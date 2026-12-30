"""Offline inspection of projected transport trials, including rejected proposals."""
import csv
import json
from pathlib import Path
from statistics import mean

root = Path("data")


def read(path):
    with path.open() as stream:
        return list(csv.DictReader(stream))


clips = {}
for label, names in [
    ('Yellelk', ['light-sim', 'light-seq', 'light-weighted', 'light-u0']),
    ('Yellbighorn', ['light-hornsim', 'light-hornseq', 'light-hornweighted', 'light-hornu0']),
    ('Förflyttad rektangel', ['translation-3', 'translation-4', 'translation-5'])
]:
    runs = []
    for j, name in enumerate(names):
        d = root/name
        reference = root/names[0]
        w, h, _, _, fps, start, *_ = (d/'params.txt').read_text().split()
        rows = read(d/'track.csv')
        tests = read(d/'sliced.csv') if j < 3 else []
        assert (d/'initial.qua').read_bytes() == (reference/'initial.qua').read_bytes()
        for i in range(len(rows)):
            file = f'source/{i:04d}.png'
            assert (d/file).read_bytes() == (reference/file).read_bytes()
            if i and j < 2:
                for stage in ['before','proposal']:
                    assert (d/stage/f'{i:04d}.png').is_file()
                assert (d/'before'/f'{i:04d}.png').read_bytes() == (reference/'before'/f'{i:04d}.png').read_bytes()
        trial = [None] + [[float(t[k]) for k in ('before_rmse','trial_rmse','flips')]
                          for t in tests if float(t['scale']) == 1]
        accepted = [0]*len(rows)
        for t in tests:
            if int(t['accepted']):
                accepted[int(t['frame'])] = float(t['scale'])
        errors = [float(r['rgb_rmse']) for r in rows]
        runs.append(dict(dir=name, trial=trial, accepted=accepted, errors=errors,
                         avg=mean(errors[1:]), total=sum(t>0 for t in accepted)))
    clips[label] = dict(w=int(w),h=int(h),start=float(start),fps=float(fps),runs=runs)

(root/'sliced.html').write_text("""<!doctype html>
<html lang="sv"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Femton · Projicerad transport</title>
<style>
body{background:#121618;color:#ebeef0;font:15px system-ui;margin:2.4vw;font-variant-numeric:tabular-nums}
main{display:grid;grid-template-columns:repeat(4,1fr);gap:10px}img{width:100%;margin:12px 0;cursor:zoom-in;display:block}
img:fullscreen{object-fit:contain;background:#101315}article{min-width:0}header,nav{display:flex;align-items:center;gap:14px;flex-wrap:wrap}
a,input{color:#c4f479;accent-color:#c4f479}input{flex:1}
h1{font-size:21px}p{color:#b9c3c6;line-height:1.55}button,select{background:#293031;border:1px solid #525b60;color:white;padding:8px;border-radius:6px;cursor:pointer}
nav{margin:14px 0 24px}table{border-collapse:collapse;max-width:900px;width:100%}td,th{border-bottom:1px solid #363d40;text-align:right;padding:8px}td:first-child,th:first-child{text-align:left}
@media(max-width:850px){main{grid-template-columns:repeat(2,1fr)}}
</style>
<header><h1>Femton / Projicerad transport</h1>
<select id="clip" aria-label="Klipp"><option>Yellelk</option><option>Yellbighorn</option><option>Förflyttad rektangel</option></select>
<select id="view" aria-label="Steg"><option>Hela försökssteget</option><option>Slutlig färgyta</option><option>Slutlig triangulering</option></select>
<a href="sliced.mp4">Hjortklippet i tredjedels hastighet ↗</a></header>
<nav><button id="prev">←</button><button id="next">→</button><input id="frame" aria-label="Bildruta" type="range" min="1" max="44" value="22"><output></output></nav>
<main></main><p id="legend"></p>
<table><thead><tr><th>Variant</th><th>Godkända steg</th><th>Slutligt RGB-RMSE i snitt</th></tr></thead><tbody></tbody></table>
<p>Försökssteget visar meshens pixelmedelvärden. Slutvyerna visar geometrin från de exporterade .qua-filerna.
Klicka på en bild för helskärm eller på metodens namn i tabellen för hela körningen.
Rektangeln har flyttats 18 px åt höger och 4 px nedåt med optiskt flöde avstängt.</p>
<script>
const clips="""+json.dumps(clips)+"""
const el=id=>document.getElementById(id),slider=el('frame')
const names=['Samtidig','Sekventiell','Viktad','Lokal transport']
for(let j=0;j<4;j++){
 const article=document.createElement('article')
 article.innerHTML='<strong></strong><img alt=""><span></span>'
 document.querySelector('main').append(article)
 const img=article.querySelector('img')
 img.onclick=()=>document.fullscreenElement?document.exitFullscreen():img.requestFullscreen()
}
function go(i){
 const {runs,start,fps}=clips[el('clip').value],view=el('view').selectedIndex
 const last=runs[0].errors.length-1
 slider.max=last;slider.value=i;i=+slider.value
 document.querySelector('output').value=i+' / '+last+' · '+(start+i/fps).toFixed(3)+' s'
 const panels=view?[[0,'source','Källbild'],[0,view===1?'mesh':'wire','Samtidig'],[1,view===1?'mesh':'wire','Sekventiell'],[2,view===1?'mesh':'wire','Viktad']]:
 [[0,'source','Källbild'],[0,'before','Före projektion'],[0,'proposal','Samtidig · full styrka'],[1,'proposal','Sekventiell · full styrka']]
 panels.forEach(([idx,stage,title],j)=>{
  const panel=document.querySelectorAll('article')[j],run=runs[idx],t=run.trial[i]
  panel.querySelector('strong').textContent=title
  panel.querySelector('img').src=run.dir+'/'+stage+'/'+String(i).padStart(4,'0')+'.png'
  panel.querySelector('span').textContent=j===0?'':'RMSE '+(view?run.errors[i]:j===1?t[0]:t[1]).toFixed(2)+
   (!view&&j>1?' · '+t[2]+' flippar · '+(run.accepted[i]===1?'godkänt':'avvisat'):'')
 })
 el('legend').textContent=view?'Efter eventuell återställning och vanlig optimering.':'Här syns även avvisade försök. Hela rörelsen bedöms före färgoptimeringen. Underkända försök återställs innan kortare steg prövas.'
 document.querySelector('tbody').innerHTML=runs.map((r,j)=>'<tr><td><a href="'+r.dir+'/index.html">'+names[j]+'</a></td><td>'+(j===3?'Per nod':r.total+' / '+last)+'</td><td>'+r.avg.toFixed(3)+'</td></tr>').join('')
}
slider.oninput=el('view').onchange=el('clip').onchange=()=>go(+slider.value)
el('next').onclick=()=>go(+slider.value+1)
el('prev').onclick=()=>go(+slider.value-1)
document.onkeydown=e=>{if(e.target!==slider&&e.target.tagName!=='SELECT'&&['ArrowLeft','ArrowRight'].includes(e.key))go(+slider.value+(e.key==='ArrowRight'?1:-1))}
go(22)
</script></html>""")
