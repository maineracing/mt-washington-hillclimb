"""Create an isolated, disposable Unreal project. Never patch the simulator checkout."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = Path.home() / 'VehicleLabExperiments'
PROJECT = ROOT / 'local/slide-sim'
PUBLIC = HERE.parents[1]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def prepare():
    source = PUBLIC / 'unreal/CarSim'
    PROJECT.mkdir(parents=True, exist_ok=False)
    for name in ('Config', 'Content', 'Source', 'Build', 'CarSim.uproject'):
        item = source / name
        (shutil.copytree if item.is_dir() else shutil.copy2)(item, PROJECT / name)
    manifest = {'revision': subprocess.check_output(['git','-C',str(PUBLIC),'rev-parse','HEAD'], text=True).strip(),
                'files': {p.relative_to(PROJECT).as_posix(): digest(p)
                          for p in sorted(PROJECT.rglob('*')) if p.is_file()}}
    (PROJECT/'baseline.json').write_text(json.dumps(manifest,indent=2))
    dest = PROJECT/'Source/CarSim'
    for name, needle, insert in [
        ('CarLab.h','    void TickDrivingSuite(', '    TSharedPtr<struct FSlideReplay> SlideReplay;\n    void TickSlideReplay(ACarPawn* Car,float Delta);\n'),
        ('CarLabGameMode.cpp','    if(TestName.StartsWith(TEXT("suite_")))', '    if(TestName==TEXT("slide_replay")){TickSlideReplay(C,D);return;}\n')]:
        path = dest/name
        text = path.read_text(encoding='utf8')
        if text.count(needle)!=1:
            raise RuntimeError('Unexpected simulator source: '+name)
        path.write_text(text.replace(needle, insert+needle),encoding='utf8')
    shutil.copy2(HERE/'SlideReplay.cpp',dest/'SlideReplay.cpp')
    print(PROJECT,manifest['revision'])


if __name__=='__main__':
    prepare()
