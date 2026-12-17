"""Private 120 Hz open-loop replay. Raw inputs, generated fixtures and runs stay in local/."""
import argparse
import csv
import datetime
import json
import math
import os
import subprocess
from bisect import bisect_right
from pathlib import Path
from prepare import ROOT, PROJECT, HERE, digest

HZ = 120
WHEELS = ('FL','FR','RL','RR')
CONTROLS = ('throttle','brake','steer')
STATE = ('x_m','y_m','z_m','roll_deg','pitch_deg','yaw_deg','vx_m_s','vy_m_s','vz_m_s')
EDITOR = Path(os.environ.get('UE_EDITOR','C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe'))


def table(path):
    with path.open(encoding='utf-8-sig',newline='') as f:
        return list(csv.DictReader(f))


def generate(rows, start, end, hold=False):
    times = [float(r['time_s']) for r in rows]
    if not times or not all(math.isfinite(t) for t in times) or not all(
            0 < b-a <= .080 for a,b in zip(times,times[1:])):
        raise ValueError('Missing, reversed or gapped driver samples')
    if not times[0] < start < end <= times[-1] or end-start>29:
        raise ValueError('Window needs a preceding and a following sample')
    i = min(range(len(times)), key=lambda k: abs(times[k]-start))
    if not 0 < i < len(rows)-1 or end-times[i]<1:
        raise ValueError('Insufficient lead-in or duration')
    seed = rows[i]
    t0 = times[i]
    def rate(key):
        delta = float(rows[i+1][key])-float(rows[i-1][key])
        return ((delta+180)%360-180)/(times[i+1]-times[i-1])
    # UE positive roll and pitch oppose the right-hand X and Y angular rates.
    # Convert the local rates to world radian-axis conventions in degrees/s.
    yaw,pitch = (math.radians(float(seed[k])) for k in ('yaw_deg','pitch_deg'))
    cy,sy,cp,sp = math.cos(yaw),math.sin(yaw),math.cos(pitch),math.sin(pitch)
    rollrate,pitchrate = rate('roll_deg'),rate('pitch_deg')
    wx = -cy*cp*rollrate + sy*pitchrate
    wy = -sy*cp*rollrate - cy*pitchrate
    state = [float(seed[k]) for k in STATE] + [wx,wy,float(seed['yaw_rate_deg_s']),
        float(seed['gear']),float(seed['road_steer_deg'])]
    state += [float(seed[w+suffix]) for suffix in ('_wheel_m_s','_travel_cm') for w in WHEELS]
    if not all(map(math.isfinite,state)) or state[12]!=1 or float(seed['speed_m_s'])<3:
        raise ValueError('Requires a moving first-gear seed with finite wheel and chassis state')
    inputs=[]
    for row in rows[i:bisect_right(times,end)+1]:
        if int(row['gear'])!=1 or int(row['target_gear'])!=1:
            raise ValueError('Input window must stay in first gear')
        u=[float(row[k]) for k in CONTROLS]
        if not (0<=u[0]<=1 and 0<=u[1]<=1 and -1<=u[2]<=1 and float(row['handbrake'])==0):
            raise ValueError('Invalid controls or unsupported handbrake use')
        inputs.append(u)
    commands=[]
    for n in range(math.floor((end-t0)*HZ)):
        t = t0+n/HZ
        j = bisect_right(times,t)-1
        alpha = 0 if hold else (t-times[j])/(times[j+1]-times[j])
        commands.append([a+(b-a)*alpha for a,b in zip(inputs[j-i],inputs[j-i+1])])
    text = 'slide-v1-120hz\n'+''.join(','.join(format(v,'.10f') for v in row)+'\n'
                                        for row in [state]+commands)
    return t0,text


def create(csv_path, folder, start, end, hold):
    rows = [r for r in table(csv_path) if r['venue']=='mini_rally' and int(r['lap'])==3]
    if len({(r['setup_revision'],r['recoveries']) for r in rows})!=1:
        raise ValueError('Expected one uninterrupted fourth Mini Rally lap')
    meta=Path(str(csv_path)+'.setups.jsonl')
    setup=next(m for m in map(json.loads,meta.read_text(encoding='utf8').splitlines())
               if m['setup_revision']==int(rows[0]['setup_revision']))
    if setup['active_car']!='670 HP' or setup['setup']['tire_type']!='Dirt' or not setup['road_wear']:
        raise ValueError('Wrong preset or wear')
    t0,text=generate(rows,start,end,hold)
    folder.mkdir(parents=True,exist_ok=False)
    (folder/'commands.txt').write_bytes(text.encode())
    (folder/'setup.json').write_text(json.dumps(setup['setup']))
    with (folder/'reference.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(r for r in rows if t0<=float(r['time_s'])<=end)
    if digest(HERE/'SlideReplay.cpp')!=digest(PROJECT/'Source/CarSim/SlideReplay.cpp'):
        raise ValueError('Reapply the private overlay and rebuild before running')
    dll=PROJECT/'Binaries/Win64/UnrealEditor-CarSim.dll'
    manifest=dict(module=digest(dll),start=t0,end=end,hz=HZ,hold=hold,source=digest(csv_path),metadata=digest(meta),
                  commands=digest(folder/'commands.txt'),setup=digest(folder/'setup.json'),
                  reference=digest(folder/'reference.csv'),overlay=digest(HERE/'SlideReplay.cpp'),
                  baseline=digest(PROJECT/'baseline.json'),source_revision=json.loads((PROJECT/'baseline.json').read_text())['revision'])
    (folder/'case.json').write_text(json.dumps(manifest,indent=2))
    return manifest


def launch(folder, name, linear, automatic, shots=None):
    dest = folder/name
    dest.mkdir()
    exe = os.environ.get('SLIDE_EDITOR',str(EDITOR))
    args = [exe,str(PROJECT/'CarSim.uproject'),'-game','-nullrhi','-nosound','-unattended','-nosplash','-NoP4',
            '-ini:Engine:[/Script/Engine.PhysicsSettings]:bTickPhysicsAsync=False',
            '-UseFixedTimeStep','-FPS=120','-FixedSeed','-CarLogEveryFrame','-CarTest=slide_replay',
            '-UserDir='+str(dest),'-CarReportPath='+str(dest/'report.json'),'-ABSLOG='+str(dest/'ue.log'),
            '-CarSetupFile='+str(folder/'setup.json'),'-SlideFile='+str(folder/'commands.txt')]
    if shots is not None:
        if not shots or len(set(shots)) != len(shots) or len(shots)>32:
            raise ValueError('Expected 1 to 32 distinct capture ticks')
        plan=dest/'plan.txt'
        plan.write_text(''.join(f'{tick}\n' for tick in sorted(shots)),encoding='ascii')
        args.remove('-nullrhi')
        args.extend(['-RenderOffscreen','-windowed','-ForceRes','-ResX=1280','-ResY=720',
                     '-NoScreenMessages','-NoVSync','-SlideShots='+str(plan)])
    if linear:
        args.append('-SlideLinear')
    if not automatic:
        args.append('-SlideFirstGear')
    (dest/'args.json').write_text(json.dumps(args))
    import time
    start=time.monotonic()
    proc=subprocess.run(args,timeout=900 if shots is not None else 240,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
    (dest/'elapsed.json').write_text(json.dumps({'process_seconds':time.monotonic()-start}))
    if proc.returncode:
        raise RuntimeError(f'Editor exited {proc.returncode}, inspect {dest}/ue.log')
    report=json.loads((dest/'report.json').read_text(encoding='utf-8-sig'))
    if not report['passed'] or report['test']!='slide_replay':
        raise RuntimeError(report)
    if report['fixed_first']==automatic:
        raise RuntimeError('Transmission mode mismatch')
    if report['curve']!=('linear' if linear else 'default'):
        raise RuntimeError('Steering mode mismatch')
    print(name, report,flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('csv',type=Path)
    parser.add_argument('--start',type=float,default=268.9)
    parser.add_argument('--end',type=float,default=276.4)
    parser.add_argument('--hold',action='store_true')
    parser.add_argument('--repeats',type=int,choices=range(1,11),default=3)
    parser.add_argument('--automatic',action='store_true',help='Diagnostic only: let the transmission shift')
    parser.add_argument('--square-control',action='store_true')
    args=parser.parse_args()
    case=ROOT/'local/slides'/datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')
    print(case,flush=True)
    if not 0<args.start<=272 or args.end<274.6:
        parser.error('Keep the full 272.0 to 274.5 s scoring window')
    create(args.csv,case,args.start,args.end,args.hold)
    for i in range(args.repeats):
        launch(case,'run-'+str(i+1),not args.square_control,args.automatic)
    from compare import compare
    result=compare(case)
    if result['repeatable'] is False:
        raise SystemExit('Repeatability failed')
