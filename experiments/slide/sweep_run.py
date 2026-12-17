"""Private paired Mini Rally sweep. Reuse one immutable input fixture for all cells."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import webbrowser
import datetime
import json
import os
import subprocess
import time
from lab_case import check_build, load, save
from run import ROOT, EDITOR, digest
from compare import require
from sweep_build import DEST, LATE, DLL, SUB

LAB=ROOT/'local/lab/control'
RUNS=ROOT/'local/rebound'
LEVELS=(100,80,120,60,140)
CELLS=[(r,off) for r in LEVELS for off in (False,True)]


def label(r,off):
    return f"r{r}-"+('off' if off else 'on')


def hash_solver(folder):
    solver,=(folder/'Saved/Telemetry').glob('*.physics.csv')
    return digest(solver)


def validate_setup(folder,r,off):
    file,=(folder/'Saved/Telemetry').glob('*.setups.jsonl')
    entry=json.loads(file.read_text(encoding='utf8').splitlines()[-1])
    require(abs(entry['lab_front_rebound']-r/100)<1e-6 and entry['lab_no_rally_grip'] is off,
            'Requested intervention did not load')
    require(entry['venue']=='mini_rally' and entry['front_bar_n_m']==1100
            and entry['compliant_suspension'] and entry['road_wear']
            and abs(entry['nominal_rear_share']-.65)<.0001,'Setup mismatch')
    return entry


def run_one(batch,base,cell,project=DEST,render=False):
    r,off,rep=cell
    folder=batch/label(r,off)/('render' if render else f'run-{rep}')
    folder.mkdir(parents=True,exist_ok=False)
    args=[os.environ.get('SLIDE_EDITOR',str(EDITOR)),str(project/'CarSim.uproject'),
          '-game','-nullrhi','-nosound','-unattended','-nosplash','-NoP4',
          '-ini:Engine:[/Script/Engine.PhysicsSettings]:bTickPhysicsAsync=False',
          '-UseFixedTimeStep','-FPS=120','-FixedSeed','-CarLogEveryFrame',
          '-UserDir='+str(folder),'-CarReportPath='+str(folder/'report.json'),
          '-ABSLOG='+str(folder/'ue.log'),'-CarSetupFile='+str(base/'setup.json'),
          '-CarTest=slide_replay','-SlideLinear','-SlideFirstGear',
          '-SlideFile='+str(base/'commands.txt'),'-LabFrontRebound='+str(r)]
    if off: args.append('-LabNoRallyGrip')
    if render:
        plan=folder/'plan.txt'
        plan.write_text(''.join(f'{tick}\n' for tick in (TURN_SHOTS if project==LATE else SHOTS)),encoding='ascii')
        args.remove('-nullrhi')
        args.extend(['-RenderOffscreen','-windowed','-ForceRes','-ResX=1280','-ResY=720',
                     '-NoScreenMessages','-NoVSync','-SlideShots='+str(plan)])
    save(folder/'args.json',args)
    start=time.monotonic()
    subprocess.run(args,timeout=300,stdin=subprocess.DEVNULL,check=True,
                   creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
    report=load(folder/'report.json')
    require(report['passed'] and report['fixed_first'] and report['curve']=='linear','Launch failed')
    validate_setup(folder,r,off)
    stamp=hash_solver(folder)
    if r==100 and not off:
        require(stamp==hash_solver(base/'run-1'),'Stock trajectory changed. Inspect build.')
    if render:
        require(stamp==hash_solver(folder.parent/'run-1'),'Rendering changed physics')
    save(folder/'done.json',dict(hash=stamp,seconds=time.monotonic()-start))
    print(label(r,off),rep,stamp[:10],flush=True)


def execute(batch,base=None,workers=2,late=False):
    base=base or LAB
    project=LATE if late else DEST
    check_build(base)
    case=load(base/'case.json')
    build=load(project/'sweep.json')
    require(build.get('late',False)==late,'Unexpected intervention timing')
    require(build['original']==case['module'] and build['parent']==case['baseline'] and
            build['overlay']==case['overlay'] and digest(project/DLL)==build['module'] and
            digest(project/SUB)==build['movement'] and digest(project/'Source/CarSim/SlideReplay.cpp')==build['overlay'],
            'Wrong project build')
    require(abs(case['start']-270.91)<.02 and digest(base/'commands.txt')==case['commands'], 'Verify the short control replay')
    batch.mkdir(parents=True,exist_ok=False)
    save(batch/'study.json',dict(build=build,case=case,levels=LEVELS,repeats=3,
          criteria='272.0-274.5 s. Strictly matched controls. Sign, timing, front support, grip saturation, moving recovery and opposite slip.'))
    print(batch,flush=True)
    run_one(batch,base,(100,False,1),project)
    jobs=[(r,off,i) for i in range(1,4) for r,off in CELLS if (r,off,i)!=(100,False,1)]
    with ThreadPoolExecutor(max_workers=workers) as pool:
        list(pool.map(lambda cell:run_one(batch,base,cell,project),jobs))


# Common clock across all four comparisons. Include the last moving frames before the abrupt stop.
SHOTS=(170,220,245,253,268,308,430)
TURN_SHOTS=(170,220,268,335,370,430,490,505)


def screenshots(batch,late=False,base=LAB):
    for r,off in CELLS[:4]:
        folder=batch/label(r,off)/'render'
        if not folder.exists():
            run_one(batch,base,(r,off,0),LATE if late else DEST,render=True)

def publish(batch,base=LAB):
    from sweep_check import review
    results={}
    for key,folder in [('approach',batch),('turn',batch/'turn')]:
        results[key]=review(folder,base)
        require(results[key]['protocol']['build'].get('late',False)==(key=='turn'),'Swapped timing')
    require(len({s for study in results.values() for x in study['cells'].values()
                 for s in x['sessions']})==60,'Reused launch')
    save(batch/'summary.json',results)
    page=Path(__file__).with_name('sweep.html.in').read_text(encoding='utf8')
    body=json.dumps(results,allow_nan=False,separators=(',',':')).replace('<',r'\u003c')
    report=batch/'index.html'
    report.write_text(page.replace('__STUDY__',body),encoding='utf8')
    return report


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--review',type=Path,help='Re-audit an existing paired batch')
    parser.add_argument('--workers',default=2,type=int,choices=(1,2,3))
    parser.add_argument('--no-shots',action='store_true',help='Skip the eight extra offscreen replays')
    parser.add_argument('--open',action='store_true')
    parser.add_argument('--control',type=Path,required=True)
    args=parser.parse_args()
    base=args.control.resolve()
    if args.review:
        batch=args.review.resolve()
    else:
        batch=RUNS/datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
        for late in (False,True):
            folder=batch/'turn' if late else batch
            execute(folder,base=base,workers=args.workers,late=late)
            if not args.no_shots:
                screenshots(folder,late,base)
    report=publish(batch,base)
    print(report)
    if args.open:
        webbrowser.open(report.as_uri())


if __name__=='__main__':
    main()
