from pathlib import Path
import csv,collections,json
root=Path.home()/'VehicleLabExperiments'/'local/corners/tour'
for course in ('mini','shag','morton'):
    data=collections.Counter()
    split=0
    path=next((root/'mixed'/course).rglob('*.physics.csv'))
    with path.open(encoding='utf-8-sig') as f:
        for r in csv.DictReader(f):
            tag=r['FL_surface']
            if tag in ('unknown','air','') or r['FL_contact']!='1':continue
            if r['RL_contact']=='1' and tag!=r['RL_surface'] and r['RL_surface'] not in ('unknown','air',''):split+=1
            data[tag]+=1
    print(course,split,'front vs rear', dict(data))
    assert split and {'g75_s25','g50_s50','damp_gravel','pave_gravel'}<=data.keys()
    for mode,balance in [('mixed','Sport'),('plain','Sport'),('stable','Stable')]:
        folder=root/mode/course
        assert json.loads((folder/'report.json').read_text(encoding='utf-8-sig'))['passed']
        events=[json.loads(l) for l in next(folder.rglob('*.setups.jsonl')).read_text(encoding='utf-8-sig').splitlines()]
        s=next(e['setup'] for e in events if e['venue'] in ('mini_rally','rally_stage'))
        assert s['dirt_balance']==balance and s['tire_type']=='Dirt' and s['car']=='670 HP', (course,mode,s['dirt_balance'])
        assert s['driver_aids']=={'traction_control':'High' if mode=='stable' else 'Auto','abs':'High'},s['driver_aids']
