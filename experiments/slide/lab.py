"""Run the private Lap 4 laboratory and publish a local, verified event gallery."""
import argparse
import datetime
import json
import os
from pathlib import Path
from run import ROOT, HERE
from lab_case import TITLES, load, save, drive, shoot, prepare_case
from lab_verify import analyze
from compare import require

LAB = ROOT/'local/lab'


def publish(root, shots=True):
    records=[]
    for name in TITLES:
        print('Auditing',name,flush=True)
        folder=root/name
        render=load(folder/'gallery.json')['pass'] if shots and (folder/'gallery.json').exists() else 'render'
        require(render=='render' or (render.startswith('render-') and render[7:].isdigit()),'Invalid pass name')
        item=analyze(root,name,render if shots else None)
        records.append(item)
    data=dict(batch=root.name,shots=shots,cases=records,
              reference=load(root/'control/summary.json')['reference'])
    template=(HERE/'lab.html').read_text(encoding='utf8')
    encoded=json.dumps(data,allow_nan=False,separators=(',',':')).replace('<','\\u003c')
    filename='index.html' if shots else 'measurements.html'
    save(root/('lab.json' if shots else 'measurements.json'),data)
    target=root/filename
    target.write_text(template.replace('__LAB_DATA__',encoded),encoding='utf8')
    print(target,flush=True)
    return target


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--source',type=Path,help='Location of the original Lap 4 CSV')
    cli.add_argument('--no-shots',action='store_true',help='Headless telemetry only')
    cli.add_argument('--open',action='store_true',help='Open the final local report on Windows')
    group=cli.add_mutually_exclusive_group()
    group.add_argument('--review',type=Path,help='Recheck an existing local batch without driving')
    group.add_argument('--capture',type=Path,help='Add rendered passes to a measured batch')
    args=cli.parse_args()
    if args.capture and args.no_shots:
        cli.error('Use --capture without --no-shots')
    if args.review or args.capture:
        root=(args.review or args.capture).resolve(strict=True)
        require(root.parent==LAB.resolve(),'Use a batch folder in local/lab')
    else:
        if not args.source or not args.source.is_file():
            cli.error('Lap 4 source missing. Specify its path with --source and keep the setup JSONL beside it.')
        root=LAB/datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')
        root.mkdir(parents=True,exist_ok=False)
        print('Private lab',root,flush=True)
        for name in TITLES:
            prepare_case(root,name,args.source)
            drive(root/name)
        # Keep results usable even on a machine that cannot initialize a GPU.
        if not args.no_shots:
            publish(root,False)
    if not args.review and not args.no_shots:
        for name in TITLES:
            p=root/name
            analyze(root,name)
            name_on_disk=load(p/'gallery.json')['pass'] if (p/'gallery.json').exists() else 'render'
            require(name_on_disk=='render' or (name_on_disk.startswith('render-') and name_on_disk[7:].isdigit()),'Invalid render folder')
            if (p/name_on_disk/'captures.sha256.json').exists():
                analyze(root,name,name_on_disk)
                continue
            if (p/name_on_disk).exists():
                name_on_disk='render-'+datetime.datetime.now().strftime('%Y%m%d%H%M%S%f')
            shoot(p,name_on_disk)
            analyze(root,name,name_on_disk)
            save(p/'gallery.json',{'pass':name_on_disk})
    page=publish(root,not args.no_shots)
    if args.open:
        import webbrowser
        webbrowser.open(page.as_uri())


if __name__=='__main__':
    main()
