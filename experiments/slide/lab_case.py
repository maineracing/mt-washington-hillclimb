"""Fixed driving protocols for the private slide laboratory."""
import json
from run import create, digest, launch, HZ, PROJECT, HERE
from compare import compare, audit, require
from brake_pair import coast
from lab_events import delayed, detect

TITLES={'control':'Short approach', 'delayed':'Later countersteer', 'coast':'No final braking', 'approach':'Full approach'}


def load(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def save(path, value):
    path.write_text(json.dumps(value,indent=2,allow_nan=False),encoding='utf8')


def commands(path):
    return [list(map(float,line.split(','))) for line in (path/'commands.txt').read_text().splitlines()[2:]]


def prepare_case(root,name,source):
    p=root/name
    case=create(source,p,268.9 if name=='approach' else 270.91,276.4,False)
    if name in ('coast','delayed'):
        file=p/'commands.txt'
        text=file.read_text()
        edit,tick=coast(text) if name=='coast' else delayed(text,case['start'])
        file.write_bytes(edit.encode('ascii'))
        case.update(control='control',original_commands=case['commands'],intervention=name,
                    first_changed_tick=tick,commands=digest(file))
        save(p/'case.json',case)


def check_build(p):
    case=load(p/'case.json')
    for file,key in [(PROJECT/'Binaries/Win64/UnrealEditor-CarSim.dll','module'),
                     (PROJECT/'baseline.json','baseline'),(HERE/'SlideReplay.cpp','overlay'),
                     (PROJECT/'Source/CarSim/SlideReplay.cpp','overlay'),
                     (p/'commands.txt','commands'),(p/'reference.csv','reference'),(p/'setup.json','setup')]:
        require(case[key]==digest(file),'Build or fixture changed: '+str(file))
    require(case['hz']==HZ and not case['hold'],'Protocol changed')


def drive(p):
    check_build(p)
    for i in range(1,4):
        print('Measuring',p.name,i,flush=True)
        launch(p,'run-'+str(i),True,False)
    require(compare(p)['repeatable'] is True,'Inconsistent measured runs')


def sample(p,run):
    rows,curve,first,shifts=audit(p/run,load(p/'case.json'),commands(p),load(p/'setup.json'))
    require(curve=='linear' and first and not shifts,'Unexpected input or gear mode')
    return rows


def shoot(p,name='render'):
    check_build(p)
    events,_=detect(sample(p,'run-1'))
    print('Rendering',p.name,events,flush=True)
    launch(p,name,True,False,sorted(set(events.values())))
