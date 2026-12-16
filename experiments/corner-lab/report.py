from pathlib import Path
import csv,json,sys
from collections import defaultdict
here=Path(__file__).resolve().parent
root=Path.home()/'VehicleLabExperiments/local/corners'
def report(folder):
    d=json.loads((folder/'report.json').read_text(encoding='utf-8-sig'))
    assert d['passed'],folder
    return d
def rows(folder):
    f=folder if folder.is_file() else next(p for p in folder.rglob('*.csv') if p.name[0].isdigit() and 'physics' not in p.name)
    with f.open(encoding='utf-8-sig') as stream:
        for r in csv.DictReader(stream):
            if not r['route_m'] or r['venue'] not in ('mini_rally','rally_stage'):continue
            yield [float(r[n] or 0) for n in ('route_m','time_s','speed_m_s','body_slip_deg','hill_offset_m','throttle','brake','steer','yaw_rate_deg_s')]+[r[w+'_surface'] for w in ('FL','FR','RL','RR')]+[r['setup_revision'],r['lap'],r['venue']]
def snapshot(p):
    return [round(p[2]*3.6,1),round(p[3],2),round(p[8],1),*p[9:13],*[round(100*v) for v in p[5:8]]]
def maps(route):
    path=root/'tour/mixed'/route
    mixed=report(path)
    bends=list(csv.DictReader((path/'Saved/bends.csv').open(encoding='utf-8-sig')))
    assert mixed['bends']==len(bends)>0 and mixed.get('different_axles'),route
    sessions={k:list(rows(root/'tour'/k/route)) for k in ('plain','mixed','stable')}
    results=[]
    for bend in bends:
        station=float(bend['station_m'])
        windows=[]
        for name,data in sessions.items():
            samples=[]
            for ds in (-12,0,12):
                point=min(data,key=lambda p:abs(p[0]-station-ds))
                assert abs(point[0]-station-ds)<1.0,(route,name,station,ds,point)
                samples.append(snapshot(point))
            windows.append(samples)
        results.append([station,float(bend['turn_deg']),windows])
    counts={v for p in sessions['mixed'] for v in p[9:13]}
    print(route,len(results),'bends',counts)
    assert {'g75_s25','g50_s50'}.issubset(counts)
    for k in sessions:
        d=report(root/'tour'/k/route)
        print(k,round(d.get('lap_s',d.get('time_s')),3),round(d['max_error_m'],3))
    return results
def perturb(mode,station):
    folder=root/'pulse'/mode/f'morton-p{station}'
    report(folder)
    points=[r for r in rows(folder) if station-3<=r[0]<=station+52]
    assert max(p[0] for p in points)>station+50
    start=next(p for p in points if p[0]>=station)
    release=next(p for p in points if p[0]>=station+4)
    after=[p for p in points if p[0]>=station+4]
    peak=max(abs(r[4]) for r in after)
    slip=max(abs(r[3]) for r in after)
    recovery=None
    for i,r in enumerate(after):
        if r[1]+.5>after[-1][1]:break
        if all(abs(q[4])<=.5 and abs(q[3])<=3 for q in after[i:] if q[1]-r[1]<=.5):
            recovery=r[1]-release[1];break
    print(station,mode,round(start[2]*3.6,2),round(peak,3),round(slip,2),recovery)
    return [round(start[2]*3.6,2),round(peak,3),round(slip,2),None if recovery is None else round(recovery,2),[[round(p[0],1),round(p[4],3),round(p[3],2)] for p in points]]
def personal(courses,path):
    keys={'nefr-2021-morton-cutoff/forward':'Morton Cutoff','nefr-2021-shag-pond/forward':'Shag Pond'}
    for file in sorted(path.glob('[0-9]*.csv'),key=lambda f:f.stat().st_mtime,reverse=True):
        setups=Path(str(file)+'.setups.jsonl')
        if not setups.is_file() or 'physics' in file.name:continue
        events=[json.loads(l) for l in setups.read_text(encoding='utf-8-sig').splitlines() if l.strip()]
        revs={str(e['setup_revision']):e for e in events}
        runs=defaultdict(list)
        for p in rows(file):
            rev,lap,venue=p[-3:]
            e=revs.get(rev,{})
            name='Mini Rally' if venue=='mini_rally' else keys.get(e.get('route'))
            if name:runs[name,rev,lap].append(p)
        personal=[]
        for (name,rev,lap),points in reversed(list(runs.items())):
            visits=[]
            for station,angle,_ in courses[name]:
                samples=[]
                for ds in (-12,0,12):
                    p=min(points,key=lambda p:abs(p[0]-station-ds))
                    samples.append(snapshot(p) if abs(p[0]-station-ds)<=2 else None)
                visits.append(samples)
            if any(any(v) for v in visits):
                s=revs.get(rev,{}).get('setup',{})
                desc=f"{file.stem} / setup {rev} / lap {lap} / "+' '.join(s.get(k,'') for k in ('car','tire_type','dirt_balance'))
                personal.append([name,desc,visits])
        if personal:return personal
    raise SystemExit('No paired rally log with corner samples found. Finish a drive, exit the game and retry.')
if __name__=='__main__':
    courses={label:maps(route) for label,route in [('Morton Cutoff','morton'),('Shag Pond','shag'),('Mini Rally','mini')]}
    pulses={n:[perturb(k,n) for k in ['plain-loose','loose','stable']] for n in [320,1170,1278]}
    template=(here/'review.html').read_text(encoding='utf-8-sig')
    drives=personal(courses,Path(sys.argv[1])) if len(sys.argv)>1 else []
    dest=root/('My corners.html' if drives else 'Corner review.html')
    print(dest,len(drives),'recorded runs')
    dest.write_text(template.replace('/*DATA*/',json.dumps([courses,pulses,drives],allow_nan=False).replace('<',r'\u003c')),encoding='utf-8')
