"""Measure load balance on the flat circle and replay the frozen gravel inputs."""
import argparse
import datetime
import os
from pathlib import Path
import subprocess
from run import ROOT, PROJECT, EDITOR, HZ, digest
from lab_case import check_build, load, save
from compare import require



def pulse(text,name):
    """Ease countersteer by 0.10 for a trapezoidal 150 ms probe. Retain pedals."""
    start={'pulse-peak':264,'pulse-return':306}[name]
    lines=text.splitlines()
    for j in range(1,19):
        i=start+j+1
        throttle,brake,steer=lines[i].split(',')
        require(float(steer)<-.1 and float(brake)==1.,'Unexpected pulse state')
        u=float(steer)+.1*min(j/4,1,(19-j)/4)
        lines[i]=','.join((throttle,brake,f'{u:.10f}'))
    return '\n'.join(lines)+'\n'


def launch(batch, base, name, rep):
    check_build(base)
    out=batch/name/('run-'+str(rep))
    out.mkdir(parents=True,exist_ok=False)
    args=[os.environ.get('SLIDE_EDITOR',str(EDITOR)),str(PROJECT/'CarSim.uproject'),
          '-game','-nullrhi','-nosound','-unattended','-nosplash','-NoP4',
          '-ini:Engine:[/Script/Engine.PhysicsSettings]:bTickPhysicsAsync=False',
          '-UseFixedTimeStep','-FPS=120','-FixedSeed','-CarLogEveryFrame',
          '-UserDir='+str(out),'-CarReportPath='+str(out/'report.json'),'-ABSLOG='+str(out/'ue.log'),
          '-CarSetupFile='+str(base/'setup.json')]
    if name.startswith('circle-'):
        _,speed,side=name.split('-')
        args+=['-CarTest=skidpad_race','-CarCircleKmh='+speed,'-CarSkidDirection='+side]
    else:
        args+=['-CarTest=slide_replay','-SlideLinear','-SlideFirstGear',
               '-SlideFile='+str(base/'commands.txt')]
        if name=='no-bar':
            args+=['-HillNoFrontBar']
        elif name in ('pulse-peak','pulse-return'):
            commands=out/'commands.txt'
            commands.write_bytes(pulse((base/'commands.txt').read_text(),name).encode())
            args[-1]='-SlideFile='+str(commands)
        else:
            raise ValueError(name)
    save(out/'args.json',args)
    save(out/'inputs.json',load(base/'case.json'))
    result=subprocess.run(args,timeout=300,stdin=subprocess.DEVNULL,
                          creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
    r=load(out/'report.json')
    print(name,rep,result.returncode,r.get('passed'),r.get('status'),flush=True)
    require(result.returncode==0 and (r['passed'] or
            (name.startswith('circle-') and r['metrics']['measured_lap_completed'])),
            f'Incomplete test at {out}')


def series(batch,base,names):
    for rep in range(1,4):
        for name in names:
            launch(batch,base,name,rep)

def main():
    from load_check import analyze,CIRCLES,EXPERIMENTS
    from load_view import publish
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--lab',type=Path,required=True,help='Verified Lap 4 control batch')
    cli.add_argument('--review',type=Path,help='Re-audit completed runs without starting Unreal')
    cli.add_argument('--open',action='store_true')
    args=cli.parse_args()
    root=ROOT/'local/load-study'
    if args.review:
        batch=args.review.resolve(strict=True)
        require(batch.parent==root.resolve(),'Choose a private load-study batch')
    else:
        batch=root/datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')
        batch.mkdir(parents=True,exist_ok=False)
        print('Writing',batch,flush=True)
        series(batch,args.lab.resolve()/'control',CIRCLES+EXPERIMENTS)
    results=analyze(batch,args.lab.resolve())
    page=publish(batch,results)
    for c in results['circles']:
        print(c['speed'],c['side'],'valid lap' if c['accepted'] else 'lap outside protocol limits',
              'balance',c['consistent'])
    print(page)
    if args.open:
        import webbrowser
        webbrowser.open(page.as_uri())
    if any(x['consistent'] is False for x in results['circles']):
        raise SystemExit('A measured steady lap failed an engineering screen')
    if not any(x['consistent'] for x in results['circles']):
        raise SystemExit('No usable steady-state measurements')


if __name__=='__main__':
    main()
