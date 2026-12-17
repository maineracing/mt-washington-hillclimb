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
    assert abs(s['front_bar_n_m']-1100*ride.get('Bar',1))<1
    for k,name in [('FB','compression_scale_front'),('RB','compression_scale_rear'),('FE','extension_scale_front'),('RE','extension_scale_rear'),('FD','damping_front_ratio'),('RD','damping_rear_ratio')]:
        assert abs(s[name]-(.45 if k.endswith('D') else 1)*ride.get(k,1))<.001,(k,s[name],f)
    assert s['setup']['parameters']['tire_grip_multiplier']==1
    assert s['setup']['parameters']['mass_kg']==1120
    if info.get('balance','loose')=='loose':assert abs(s['nominal_rear_share']-ride.get('Share',.72))<.001
    assert s['route']=='nefr-2021-morton-cutoff/forward'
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
    pre=window[:66]
    def axle(side):return sum(float(r[side+'L_drive_Nm'])+float(r[side+'R_drive_Nm']) for r in pre)/len(pre)
    return dict(rear=round(axle('R')),front=round(axle('F')),nominal=s['nominal_rear_share'],start=m['gate'],at18=m['brake'],peak=round(max(abs(float(p['hill_offset_m'])) for p in actual),3),slip=m['slip'],empty=round(zero,3),ok=ok,
        line=[[round(float(r['time_s'])-t,3),float(r['hill_offset_m']),float(r['body_slip_deg'] or 0)] for r in actual],release=info.get('release',9))

def compare(group,left,right):
    a,first=left.split('/')
    b,second=right.split('/')
    assert js(base/a/'hashes.json')==js(base/b/'hashes.json')
    result=[]
    for folder in sorted((base/a).glob('*-'+first)):
        key=folder.name.split('-')[0]
        other=base/b/((a if b=='advanced' else '')+key+'-'+second)
        assert (folder/'Saved/driver.csv').read_bytes()==(other/'Saved/driver.csv').read_bytes()
        params=js(folder/'conditions.json')
        raw=js(other/'conditions.json')
        assert params.pop('ride')=={'Front':.90,'Rear':1.05}
        assert raw.pop('ride')=={'Front':.90,'Rear':1.05,'FD':.85,'RD':.80}
        assert params==raw and params['mixed'] and params['extra']==['-RecordedGear','-GravelRide','-RallyBalance']
        old,new=case(folder),case(other)
        assert abs(old['start']-new['start'])<.2,(group,key)
        result.append([group,key,old,new,params])
    for j,p in enumerate(['Rally Springs','Soft'],2):
        print(group,p,sum(r[j]['ok'] for r in result),'/',len(result),'median peak',round(statistics.median(r[j]['peak'] for r in result),2),''.join('+' if r[j]['ok'] else '-' for r in result))
    return result
if __name__=='__main__':
    pairs=[]
    for args in [('guard','guard/old','progress/new'),('holdout','holdout/old','progress/new'),('pedal','pedals/old','advanced/new'),('trim','trim/old','advanced/new'),('range','range/old','advanced/new'),('reaction','reaction/ref','advanced/new')]:
        pairs.extend(compare(*args))
    assert len(pairs)==57,len(pairs)
    assert all(new['ok'] for g,k,old,new,o in pairs if (g=='guard' or (g=='range' and k=='s113')) and old['ok'])
    (base/'final-pairs.json').write_text(json.dumps(pairs,allow_nan=False),encoding='utf-8')
    html=Path(__file__).with_name('compare.html')
    if html.exists():
        (base/'Morton balance.html').write_text(html.read_text(encoding='utf-8-sig').replace('/*RUNS*/',json.dumps(pairs,allow_nan=False).replace('<',r'\u003c')),encoding='utf-8')
