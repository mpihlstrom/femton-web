"""Pack only measurements into the offline viewer. Renders remain separate PNGs."""
import csv,json,shutil
from pathlib import Path
from statistics import mean,median
root=Path('data/tear-video')
def read(path):
    with path.open() as stream: return list(csv.DictReader(stream))
def pack(d,count):
    track=read(d/'track.csv')
    assert len(track)==count
    for key in ['mesh','wire','qua']:
        assert len(list((d/key).glob('*')))==count
    out=[dict(error=round(float(r['final_rmse']),2),live=[],created=0) for r in track]
    stats=dict(rmse=round(mean(float(r['final_rmse']) for r in track[1:]),3),
               change=round(mean(float(r['change_rmse']) for r in track[1:]),3))
    if (d/'pairs.csv').exists():
        pairs={}
        for r in read(d/'pairs.csv'):
            f,b,k=map(int,(r['frame'],r['birth'],r['pair']))
            rec=pairs.setdefault(k,dict(birth=b,days={}))
            assert b==rec['birth']
            phase=r['phase']
            if f==b and phase=='before':
                rec['initial']=float(r['gap'])
                x,y=float(r['px']),float(r['py'])
                rec['border']=min(x,y,512-x,512-y)<21
                out[f]['created']+=1
            if f==b and phase=='transport':
                rec['moving']=float(r['gap'])
            if phase=='final' and r['gap']:
                rec['days'][f-b]=float(r['gap'])
                if f-b<=15:
                    out[f]['live'].append([k,f-b]+[round(float(r[col]),5) for col in ['px','py','qx','qy']])
        rows=list(pairs.values())
        assert len(rows)==sum(r['method']=='tear' for r in read(d/'births.csv'))
        stats.update(born=len(rows),opened=sum(r['moving']>r['initial'] for r in rows),
                     border=sum(r['border'] for r in rows),gap=round(median(r['moving'] for r in rows),2))
        for t in (0,1,5,15):
            eligible=[r for r in rows if r['birth']+t<count]
            survivors=[r['days'][t] for r in eligible if t in r['days']]
            stats[str(t)]=[len(survivors),len(eligible),round(median(survivors),2) if survivors else None,
                            sum(g>1 for g in survivors)]
    print(d,stats)
    return dict(frames=out,stats=stats)
data={}
for key,count in [('late',44),('dense',44),('',202)]:
    modes=['control','direct','sectors','border']
    if key=='late': modes.append('window')
    data[key]={m:pack(root/key/m,count) for m in modes}
(root/'pair-runs.js').write_text('const runs='+json.dumps(data,separators=(',',':')))
shutil.copy(Path(__file__).with_name('video-tear.html'),root/'index.html')
