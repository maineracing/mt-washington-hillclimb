"""Replay a frozen lap-four case without its final brake application."""
import datetime
import json
import shutil
import sys
from pathlib import Path

from compare import require, compare
from run import ROOT, PROJECT, HERE, HZ, digest, launch


def coast(text):
    lines = text.splitlines()
    require(lines[0] == 'slide-v1-120hz', 'Unsupported commands')
    controls = [x.split(',') for x in lines[2:]]
    brake = [float(x[1]) for x in controls]
    peak = next((i for i, b in enumerate(brake) if b >= .9), None)
    require(peak is not None and min(brake[peak:]) >= .9, 'Expected one terminal hard stop')
    first = peak
    while first and brake[first-1] > 0:
        first -= 1
    require(first > 0 and all(float(x[0]) == 0 for x in controls[first:]), 'Expected a coastable stop')
    for x in controls[first:]:
        x[1] = '0.0000000000'
    return '\n'.join(lines[:2] + [','.join(x) for x in controls]) + '\n', first


def paired_report(base, output):
    from compare import audit, features, recovery, START, END
    from traces import plot
    def collect(folder):
        case = json.loads((folder/'case.json').read_text())
        commands = [list(map(float, x.split(','))) for x in
                    (folder/'commands.txt').read_text().splitlines()[2:]]
        setup = json.loads((folder/'setup.json').read_text())
        rows = [audit(folder/('run-'+str(i)),case,commands,setup)[0] for i in range(1,4)]
        require(rows[0]==rows[1]==rows[2], 'Variation between repeats')
        return case, rows[0]

    a, braking = collect(base)
    b, coasting = collect(output)
    text, index = coast((base/'commands.txt').read_text())
    require(text==(output/'commands.txt').read_text(), 'Unexpected input difference')
    require(all(a[k]==b[k] for k in a if k!='commands'), 'Unmatched protocols')
    require(braking[:index]==coasting[:index], 'Entry states differ')
    require(all(x['steer']==y['steer'] and x['throttle']==y['throttle']
                for x,y in zip(braking,coasting)), 'Unmatched steering or throttle')
    summary = dict(matched_ticks=index,first_change_s=braking[index]['time'])
    for name, rows in [('brake',braking),('coast',coasting)]:
        window = [x for x in rows if START<=x['time']<=END]
        events = features(window)
        events.update(recovery(rows, events['peak_s']))
        events['end_speed_kmh'] = window[-1]['speed']*3.6
        events['end_slip_deg'] = window[-1]['body_slip_deg']
        events['end_s'] = window[-1]['time']
        summary[name] = events
    (output/'brake-pair.json').write_text(json.dumps(summary,indent=2,allow_nan=False))
    plot(output,braking,[coasting],dict(runs=[{}]),paired=True)
    print(summary)


def run(base):
    output = ROOT/'local/slides'/('coast-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
    case = json.loads((base/'case.json').read_text())
    for file, key in [(PROJECT/'Binaries/Win64/UnrealEditor-CarSim.dll','module'),
                      (PROJECT/'baseline.json','baseline'),(HERE/'SlideReplay.cpp','overlay'),
                      (PROJECT/'Source/CarSim/SlideReplay.cpp','overlay'),
                      (base/'commands.txt','commands'),(base/'reference.csv','reference'),
                      (base/'setup.json','setup')]:
        require(digest(file) == case[key], 'Changed baseline file ' + str(file))
    require(case['hz']==HZ and not case['hold'], 'Need interpolated inputs at 120 Hz')
    control = compare(base)
    require(control['repeatable'] and control['runs'][0]['fixed_first'] and
            control['runs'][0]['curve']=='linear', 'Need repeatable linear first-gear control')
    text, index = coast((base/'commands.txt').read_text())
    output.mkdir(parents=True,exist_ok=False)
    print(output,flush=True)
    for file in ['setup.json','reference.csv']:
        shutil.copyfile(base/file,output/file)
    (output/'commands.txt').write_bytes(text.encode())
    case.update(control=base.name, original_commands=case['commands'], intervention='omit final brake',
                first_changed_tick=index, commands=digest(output/'commands.txt'))
    (output/'case.json').write_text(json.dumps(case,indent=2))
    for i in range(1,4):
        launch(output,'run-'+str(i),True,False)
    result = compare(output)
    require(result['repeatable'] is True, 'Inconsistent runs')
    paired_report(base, output)
    return output


if __name__ == '__main__':
    run(Path(sys.argv[1]).resolve())
