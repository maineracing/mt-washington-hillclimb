import os
from pathlib import Path
import csv,json,bisect,sys,subprocess,shutil,hashlib,concurrent.futures
root=Path.home()/'VehicleLabExperiments'
exe=Path(os.environ.get('CARSIM_EXE',Path(__file__).resolve().parents[2]/'builds/windows/CarSim/Binaries/Win64/CarSim-Win64-Shipping.exe'))
stage=Path.home()/'MaineRacing/Stages/nefr-2021-morton-cutoff.mrstage'
def read(path):
    with path.open(encoding='utf-8-sig') as stream:
        return [r for r in csv.DictReader(stream) if r['venue']=='rally_stage']
def lerp(rows,field,value,get):
    axis=[float(r[field]) for r in rows]
    i=max(1,min(len(rows)-1,bisect.bisect_left(axis,value)))
    a,b=[float(r[get]) for r in rows[i-1:i+1]]
    return a+(b-a)*max(0,min(1,(value-axis[i-1])/max(.000001,axis[i]-axis[i-1])))
def script(rows,gate=1110,kph=113.5,lead=16,gain=1.,offset=-.85,gas=.32,release=9,shift=0,unwind=None,pedal=1.,**_):
    start=lerp(rows,'route_m',gate,'time_s')
    values=[(gate,kph/3.6,lead),(gain,offset,gas)]
    for j in range(186):
        dt=j/30
        if dt>=release:values.append((-1,0,0));continue
        t=start+dt+shift
        gas_cmd,brake_cmd,steer=map(lambda k:lerp(rows,'time_s',t,k),('throttle','brake','steer'))
        if dt<.62:gas_cmd*=pedal
        if unwind is not None and dt>unwind:
            steer*=max(0,1-(dt-unwind)/.35)
            if dt>=3:gas_cmd=brake_cmd=0.
        values.append((gas_cmd,brake_cmd,steer))
    return ''.join(','.join(f'{v:.7f}' for v in vec)+'\n' for vec in values)
def frames(out):
    return read(next(p for p in out.rglob('2*.csv') if 'physics' not in p.name))
def measure(out,verbose=False):
    d=json.loads((out/'report.json').read_text(encoding='utf-8-sig'))
    s=frames(out)
    if 'start_time' not in d:raise ValueError((d,s[-1]['route_m']))
    start=d['start_time']
    def at(t):return min(s,key=lambda r:abs(float(r['time_s'])-start-t))
    def val(r):return [round(float(r[k] or 0)*(3.6 if k=='speed_m_s' else 1),2) for k in ('route_m','speed_m_s','hill_offset_m','yaw_deg','yaw_rate_deg_s','body_slip_deg','steer','brake','gear')]
    if verbose:
        for dt in [-1.,-.5,0,.5,1,1.5,1.8,2,2.3,2.5,3,3.5,4,5,6]:print(dt,val(at(dt)))
    return [round(d['gate_speed'],1),*val(at(0))[2:6],val(at(1.8))[1],*(val(at(t))[2] for t in (1.3,2.4,3.0,4,6))]
def run(folder,name,rows,**args):
    out=folder/name
    out.mkdir(parents=True,exist_ok=False)
    library=out/'stages'
    library.mkdir()
    shutil.copy2(stage,library)
    saved=out/'Saved'
    saved.mkdir()
    (saved/'driver.csv').write_text(script(rows,**args),encoding='ascii')
    report=out/'report.json'
    cmd=[str(exe),'-Deterministic','-nullrhi','-unattended','-nosound','-nosplash','-CarLogEveryFrame',f'-UserDir={out}','-CarTest=rally_stage',f'-CarReportPath={report}',f'-RallyStageDir={library}','-MortonRun']
    if not args.get('mixed',False):cmd.append('-BaseRally')
    if args.get('balance','loose')=='loose':cmd.append('-LooseTest')
    if args.get('balance')=='stable':cmd.append('-StableTest')
    for key,v in args.get('ride',{}).items():cmd.append(f'-Ride{key}={v}')
    cmd.extend(args.get('extra',[]))
    (out/'conditions.json').write_text(json.dumps(args))
    rc=subprocess.run(cmd,timeout=180)
    if not report.exists():raise RuntimeError((rc.returncode,out))
    d=json.loads(report.read_text(encoding='utf-8-sig'))
    if not d['passed']:print(name,'failed gate',flush=True);return
    print(name,measure(out),flush=True)
    assert rc.returncode==0
def batch(base,name,cases,path,revision,workers=3):
    rows=[r for r in read(path) if r['setup_revision']==str(revision) and 950<float(r['route_m'])<=1210]
    assert rows and min(float(r['route_m']) for r in rows)<1040
    folder=base/name
    folder.mkdir(parents=True,exist_ok=False)
    dig=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
    (folder/'hashes.json').write_text(json.dumps({p.name:dig(p) for p in [exe,stage,path]}))
    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
        jobs=[pool.submit(run,folder,k,rows,**v) for k,v in cases.items()]
        for job in jobs:job.result()
def main(base):
    batch(base,sys.argv[1],json.loads((base/(sys.argv[1]+'.json')).read_text(encoding='utf-8-sig')),Path(sys.argv[2]),int(sys.argv[3]))
