"""Audit each fresh launch before comparing trajectories. Do not time-warp outputs."""
from traces import plot
import itertools
import json
import math
import sys
from pathlib import Path
from run import HZ, table, digest

CHANNELS=('x_m','y_m','yaw_rate_deg_s','road_steer_deg','body_slip_deg','steer','brake','throttle','vx_m_s','vy_m_s')
START, END = 272., 274.5


def require(ok,reason):
    if not ok:
        raise ValueError(reason)


def fields(row):
    v={k:float(row[k]) if row[k] else None for k in CHANNELS}
    require(all(math.isfinite(x) if x is not None else k=='body_slip_deg' for k,x in v.items()),'bad channel')
    v['speed']=math.hypot(v['vx_m_s'],v['vy_m_s'])
    v['time']=float(row['time_s'])
    return v


def rms(values):
    return math.sqrt(sum(x*x for x in values)/len(values))


def reversal(rows,key):
    for a,b in zip(rows,rows[1:]):
        if a[key]>0>=b[key]:
            return a['time']+(b['time']-a['time'])*a[key]/(a[key]-b[key])
    return None


def features(rows):
    valid=[x for x in rows if x['body_slip_deg'] is not None]
    peak=min(valid,key=lambda x:x['body_slip_deg']) if valid else None
    wheel=reversal(rows,'road_steer_deg')
    yaw=reversal(rows,'yaw_rate_deg_s')
    return dict(peak_deg=peak['body_slip_deg'] if peak else None,peak_s=peak['time'] if peak else None,
                yaw_peak=max(x['yaw_rate_deg_s'] for x in rows),command_zero=reversal(rows,'steer'),wheel_zero=wheel,yaw_zero=yaw,
                reversal_s=yaw-wheel if yaw and wheel else None,
                missing=len(rows)-len(valid))


def recovery(rows, peak_time):
    """Separate counter-yaw from sustained low slip at speed, and from a stop."""
    start=None
    settled=None
    for row in rows:
        if peak_time is None or row['time']<peak_time:
            continue
        if row['speed']<.5:
            return dict(moving_settled_s=settled,slow_s=row['time'])
        if row['speed']>5 and row['body_slip_deg'] is not None and abs(row['body_slip_deg'])<5 and abs(row['yaw_rate_deg_s'])<15:
            if start is None:
                start=row['time']
            if settled is None and row['time']-start>=.25:
                settled=start
        else:
            start=None
    return dict(moving_settled_s=settled,slow_s=None)


def errors(pairs):
    metrics={}
    for k in ['road_steer_deg','yaw_rate_deg_s','speed','body_slip_deg']:
        vals=[x[k]-y[k] for x,y in pairs if x[k] is not None and y[k] is not None]
        metrics[k]=rms(vals) if len(vals)==len(pairs) else None
    metrics['planar_m']=rms([math.hypot(x['x_m']-y['x_m'],x['y_m']-y['y_m']) for x,y in pairs])
    return metrics


def entry_diagnostics(pairs):
    """Split at the onset of the first near-full brake application, without retiming the replay."""
    onset=next((i for i,(x,y) in enumerate(pairs) if x['brake']>=.90),len(pairs))
    if onset<len(pairs):
        while onset>0 and pairs[onset-1][0]['brake']>0:
            onset-=1
    before,after=pairs[:onset],pairs[onset:]
    def sample(row):
        return {k:row[k] for k in ('time','brake','speed','road_steer_deg','yaw_rate_deg_s','body_slip_deg')}
    # Largest difference before braking. Include the actual timestamp and both states.
    worst=max(before,key=lambda p:abs(p[0]['yaw_rate_deg_s']-p[1]['yaw_rate_deg_s']),default=None)
    return dict(brake_s=after[0][0]['time'] if after else None,
                before_brake_rmse=errors(before) if before else None,
                from_brake_rmse=errors(after) if after else None,
                max_pre_brake_yaw_error_pair=[sample(x) for x in worst] if worst else None)


def fidelity(a,b,e):
    return (not a['missing'] and not b['missing'] and
            abs(a['peak_deg']-b['peak_deg'])<=5 and abs(a['peak_s']-b['peak_s'])<=.25
            and e['yaw_rate_deg_s']<=15 and e['road_steer_deg']<=2 and e['planar_m']<=2
            and a['yaw_zero'] is not None and b['yaw_zero'] is not None
            and abs(a['yaw_zero']-b['yaw_zero'])<=.25)


def spread(repeats):
    result=dict(planar_m=0.,yaw_rate_deg_s=0.,road_steer_deg=0.)
    for first,second in itertools.combinations(repeats,2):
        require(len(first)==len(second),'run lengths differ')
        for a,b in zip(first,second):
            result['planar_m']=max(result['planar_m'],math.hypot(a['x_m']-b['x_m'],a['y_m']-b['y_m']))
            for k in ('yaw_rate_deg_s','road_steer_deg'):
                result[k]=max(result[k],abs(a[k]-b[k]))
    ok=result['planar_m']<=.10 and result['yaw_rate_deg_s']<=1 and result['road_steer_deg']<=.25
    return result,ok if len(repeats)>=3 else None


def audit(folder,case,commands,setup):
    report=json.loads((folder/'report.json').read_text(encoding='utf-8-sig'))
    require(report['passed'] and report['test']=='slide_replay' and report['frames']==len(commands),'incomplete launch')
    driver,=[p for p in folder.rglob('*.csv') if not p.name.endswith('.physics.csv') and p.parent.name=='Telemetry']
    info=[json.loads(l) for l in Path(str(driver)+'.setups.jsonl').read_text(encoding='utf8').splitlines()]
    meta=next(m for m in reversed(info) if m['venue']=='mini_rally')
    require(meta['setup']==setup and meta['active_car']=='670 HP' and meta['road_wear'],'setup mismatch')
    origin=report['start_s']
    frames=[x for x in table(driver) if float(x['time_s'])>=origin-.0001 and x['venue']=='mini_rally']
    require(len(frames)>=len(commands),'driver rows missing')
    frames=frames[:len(commands)]
    rows=[fields(x) for x in frames]
    for i,row in enumerate(rows):
        require(abs(row['time']-origin-i/HZ)<.0002,'irregular driver clock')
        row['time']=case['start']+i/HZ
    steps=[int(x['physics_step']) for x in frames]
    physics=[x for x in table(Path(str(driver)+'.physics.csv')) if x['setup_revision']==str(meta['setup_revision'])]
    solver=[int(x['step']) for x in physics]
    require(solver and all(not int(x['dropped']) and abs(float(x['dt_s'])-1/HZ)<1e-5 for x in physics),'solver drop or timestep')
    require(all(b==a+1 for a,b in zip(solver,solver[1:])) and set(steps)<=set(solver),'solver discontinuity')
    require(all(b==a+1 for a,b in zip(steps,steps[1:])),'driver to solver misalignment')
    worst=max(abs(x[k]-u[j]) for x,u in zip(rows,commands) for j,k in enumerate(('throttle','brake','steer')))
    require(worst<=.00051,f'command mismatch {worst}')
    mode = report.get('fixed_first',False)
    shifts = sum(int(row['gear'])!=1 or int(row['target_gear'])!=1 for row in frames)
    require(not mode or shifts==0, 'first gear was not retained')
    return rows,report['curve'],mode,shifts


def compare(path):
    case=json.loads((path/'case.json').read_text())
    for file,tag in [('commands.txt','commands'),('setup.json','setup'),('reference.csv','reference')]:
        require(digest(path/file)==case[tag],'fixture changed')
    ref=[fields(x) for x in table(path/'reference.csv')]
    window=[x for x in ref if START<=x['time']<=END]
    require(window and window[0]['time']-START<.08 and END-window[-1]['time']<.08,'truncated comparison')
    commands=[list(map(float,line.split(','))) for line in (path/'commands.txt').read_text().splitlines()[2:]]
    setup=json.loads((path/'setup.json').read_text())
    summary={'reference':features(window),'runs':[]}
    summary['reference'].update(recovery(ref,summary['reference']['peak_s']))
    repeats=[]
    for folder in sorted(path.glob('run-*')):
        rows,curve,mode,shifts=audit(folder,case,commands,setup)
        repeats.append(rows)
        def pair(x):
            i=round((x['time']-case['start'])*HZ)
            require(0<=i<len(rows),'comparison outside replay')
            return (x,rows[i])
        pairs=[pair(x) for x in window]
        before=[pair(x) for x in ref if x['time']<START]
        b=features([x[1] for x in pairs])
        b.update(recovery(rows,b['peak_s']))
        e=errors(pairs)
        summary['runs'].append(dict(run=folder.name,curve=curve,fixed_first=mode,shifted_frames=shifts,frames=len(rows),events=b,rmse=e,
                                    entry=entry_diagnostics(pairs),lead_rmse=errors(before) if before else None,
                                    matches_drive=shifts==0 and fidelity(summary['reference'],b,e)))
    require(len({(r['curve'],r['fixed_first']) for r in summary['runs']})==1,'missing or mixed curve')
    summary['spread'],summary['repeatable']=spread(repeats)
    summary['matches_drive']=all(r['matches_drive'] for r in summary['runs'])
    (path/'summary.json').write_text(json.dumps(summary,indent=2,allow_nan=False))
    plot(path,ref,repeats,summary)
    print(path.name,summary['repeatable'],summary['matches_drive'],summary['spread'])
    print(summary['runs'][0])
    return summary


if __name__=='__main__':
    result=compare(Path(sys.argv[1]))
    if result['repeatable'] is not True or ('--require-match' in sys.argv and not result['matches_drive']):
        sys.exit(1)
