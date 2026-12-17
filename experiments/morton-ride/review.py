from drive import base,frames,read
from metrics import metrics
import json,csv,statistics
from pathlib import Path
def js(f):return json.loads(f.read_text(encoding='utf-8-sig'))
def case(f):
    info=js(f/'conditions.json')
    m=metrics(f)
    t=m['start']
    series=frames(f)
    actual=[r for r in series if -.0001<=float(r['time_s'])-t<5.8-.0001]
    s=next(json.loads(l) for l in next(f.rglob('*.setups.jsonl')).read_text(encoding='utf-8-sig').splitlines() if 'wheel_rate_front_n_m' in l)
    ride=info.get('ride',{})
    assert s['setup']['car']=='670 HP' and s['setup']['tire_type']=='Dirt' and s['peak_torque_nm']==922
    assert abs(s['wheel_rate_front_n_m']-50000*ride.get('Front',1))<1 and abs(s['wheel_rate_rear_n_m']-48000*ride.get('Rear',1))<1
    assert s['front_bar_n_m']==1100 and abs(s['damping_rear_ratio']-.45)<.001 and abs(s['damping_front_ratio']-.45)<.001
    if info.get('balance','loose')=='loose':
        assert s['setup']['dirt_balance']=='Loose' and set(s['setup']['driver_aids'].values())=={'Low'}
    assert len(actual)>=173 and m['sync']<.1 and actual[0]['gear']=='2'
    last=actual[-15:]
    ok=all(abs(float(r['hill_offset_m']))<=1 and abs(float(r['body_slip_deg'] or 100))<=3 and float(r['speed_m_s'])>=10 and all(r[w+'_contact']=='1' for w in ('FL','FR','RL','RR')) for r in last)
    ph=read(next(f.rglob('*.physics.csv')))
    # Match the first raw driver request by timestamp and exact actor location across log clocks.
    key=lambda p:abs(float(p['x_m'])-float(actual[0]['x_m']))+abs(float(p['y_m'])-float(actual[0]['y_m']))
    j=min(range(len(ph)),key=lambda n:key(ph[n]))
    assert key(ph[j])<.02
    window=ph[j:j+342]
    assert len(window)==342 and all(int(r['dropped'])==0 and abs(float(r['dt_s'])-1/120)<.00001 for r in window)
    zero=sum(min(float(r[w+'_tire_load_N'] or 0) for w in ('RL','RR'))<1 for r in window)/120
    return dict(start=m['gate'],at18=m['brake'],peak=m['wide'],slip=m['slip'],empty=round(zero,3),ok=ok,
        line=[[round(float(r['time_s'])-t,3),float(r['hill_offset_m']),float(r['body_slip_deg'] or 0)] for r in actual],release=info.get('release',9))
def review():
    alltests=[]
    for group in ['validate','checks','unwind','stable']:
        for trial in sorted((base/group).glob('*-stock')):
            other=trial.with_name(trial.name[:-5]+'front')
            assert (trial/'Saved/driver.csv').read_bytes()==(other/'Saved/driver.csv').read_bytes()
            name=trial.name[:-6]
            a,b=case(trial),case(other)
            assert abs(a['start']-b['start'])<.2
            alltests.append([group,name,a,b])
        subset=[p for p in alltests if p[0]==group]
        print(group,len(subset))
        for j in [2,3]:
            print('recovered',[n for g,n,a,b in subset if (a if j==2 else b)['ok']],'median peak',statistics.median(r[j]['peak'] for r in subset))
    for g,n,a,b in alltests:
        if g=='validate' and n=='center':print([{k:v for k,v in c.items() if k!='line'} for c in (a,b)])
    (base/'comparison.json').write_text(json.dumps(alltests,allow_nan=False),encoding='utf-8')
    return alltests
if __name__=='__main__':
    alltests=review()
    template=Path(__file__).with_name('review.html')
    if template.exists():(base/'Morton recovery.html').write_text(template.read_text(encoding='utf-8-sig').replace('/*RUNS*/',json.dumps(alltests,allow_nan=False).replace('<',r'\u003c')),encoding='utf-8')
