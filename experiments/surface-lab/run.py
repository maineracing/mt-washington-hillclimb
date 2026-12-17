import os
from pathlib import Path
import json,sys,subprocess
root=Path.home()/'VehicleLabExperiments'
game,series,*tests=sys.argv[1:]
assert game in ('CarSim-Forest','CarSim-Surfaces','editor')
for test in tests:
    folder=root/'local/surfaces'/series/test
    folder.mkdir(parents=True)
    result=folder/'report.json'
    cmd=[str(Path(os.environ.get('CARSIM_EXE',Path(__file__).resolve().parents[2]/'builds/windows/CarSim/Binaries/Win64/CarSim-Win64-Shipping.exe'))),'-Deterministic']
    if game=='editor':
        cmd=[os.environ.get('UE_EDITOR','C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe'),str(Path(__file__).resolve().parents[2]/'unreal/CarSim/CarSim.uproject'),'-game','-NoLiveCoding','-benchmark','-fps=30','-FixedSeed',f'-abslog={folder}/log.txt']
    preview=test.endswith('-view')
    cmd+=['-unattended','-nosound','-nosplash',f'-UserDir={folder}',f'-CarTest={test.split("-")[0]}',f'-CarReportPath={result}',f'-RallyStageDir={folder}/empty']
    cmd+=['-RenderOffscreen','-windowed','-ResX=1920','-ResY=1080','-ForceRes','-MixPreview'] if preview else ['-nullrhi']
    print(test,flush=True)
    subprocess.run(cmd,check=True,timeout=500)
    data=json.loads(result.read_text(encoding='utf-8-sig'))
    print(str(data)[-385:],flush=True)
    assert data['passed']
