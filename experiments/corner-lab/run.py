import os
from pathlib import Path
import json,subprocess,shutil,sys
root=Path.home()/'VehicleLabExperiments'
base=root/'local/corners'
series,mode,*names=sys.argv[1:]
exe=Path(os.environ.get('CARSIM_EXE',Path(__file__).resolve().parents[2]/'builds/windows/CarSim/Binaries/Win64/CarSim-Win64-Shipping.exe'))
for name in names:
    route=name.split('-')[0]
    mini=route=='mini'
    stage=route in ('shag','morton')
    test='rally_stage' if stage else 'rally' if mini else route
    out=base/series/mode/name
    out.mkdir(parents=True,exist_ok=False)
    library=out/'stages'
    library.mkdir()
    if stage:
        if (root/'RallyKit').is_dir():
            shutil.copytree(root/'RallyKit',out/'Saved/RallyKit',ignore=shutil.ignore_patterns('*.png','placements.json'))
        if route=='shag':shutil.copy2(Path.home()/'MaineRacing/Stages/nefr-2021-shag-pond.mrstage',library)
        else:shutil.copy2(Path.home()/'MaineRacing/Stages/nefr-2021-morton-cutoff.mrstage',library)
    report=out/'report.json'
    cmd=[str(exe),'-Deterministic','-unattended','-nosound','-nosplash','-CarLogEveryFrame',f'-UserDir={out}',f'-CarTest={test}',f'-CarReportPath={report}',f'-RallyStageDir={library}']
    if mode not in ('old','daily'):cmd+=['-CornerTrace']
    if mode=='old' or mode.startswith('plain'):cmd+=['-BaseRally']
    if 'loose' in mode:cmd+=['-LooseTest']
    if 'stable' in mode:cmd+=['-StableTest']
    if '-p' in name:cmd+=[f"-BendPulse={int(name.split('-p')[1].removesuffix('-view'))}"]
    if name.endswith('-view'):cmd+=['-RenderOffscreen','-windowed','-ResX=1920','-ResY=1080','-ForceRes','-BendPhoto']
    else:cmd+=['-nullrhi']
    print(name,mode,flush=True)
    rc=subprocess.run(cmd,timeout=540)
    data=json.loads(report.read_text(encoding='utf-8-sig'))
    print({k:v for k,v in data.items() if k in ('key','lap_s','time_s','passed','max_error_m','bends','different_axles','distance_m')},flush=True)
    if stage:assert route in data['key']
    if name.endswith('-view'):assert list(out.rglob('curve.png'))
    if '-p' not in name:assert data['passed'] and rc.returncode==0
