"""Audit the full paired front-rebound and grip matrix on the original input clock."""
from statistics import mean, median
import math
from run import digest, WHEELS, HZ
from lab_case import load, commands
from compare import require, audit, recovery, features
from lab_verify import logframes, verify_images
from load_check import force_check, limit_ratio, peak_load
from sweep_run import CELLS, LEVELS, SHOTS, TURN_SHOTS, label, validate_setup, hash_solver

def infer(x,w):
    # On the active compliant suspension, infer the main damping coefficient
    # independently of force clipping and bar loading from shaft velocity.
    if not x[w+'_damper_m_s'] or not x[w+'_pre_bar_N']:
        return None
    travel=float(x[w+'_trace_compression_cm'])
    speed=float(x[w+'_damper_m_s'])
    support=float(x[w+'_pre_bar_N'])
    if not (4.25<travel<30 and .05<abs(speed)<1.5 and support>150):
        return None
    spring=600*(travel-2.5)
    slope=.12 if speed>0 else .26
    v=math.copysign(min(abs(speed),.12)+slope*max(0,abs(speed)-.12),speed)
    return (support-spring)/v


def grip_factor(physics):
    # Full service brake turns off corner-load relief. Select only the
    # high-slip, fully blended Sport plateau for a clean factor check.
    ratios=[]
    for j,x in physics.items():
        prev=physics.get(j-1)
        if not prev or float(x['brake'])!=1 or float(prev['brake'])!=1:
            continue
        if abs(float(prev['FL_steer_deg']))<6 or float(prev['rear_disconnect'])!=0 or float(prev['throttle'])!=0:
            continue
        if not all(prev[w+'_slip_deg'] for w in WHEELS[2:]):
            continue
        if mean(abs(float(prev[w+'_slip_deg'])) for w in WHEELS[2:])<10:
            continue
        if any(x[w+'_surface']!='gravel' or not x[w+'_road_grip'] or float(x[w+'_tire_load_N'])<150 for w in WHEELS):
            continue
        ratios.append([limit_ratio(x,w) for w in WHEELS])
    return [median(c) for c in zip(*ratios)],len(ratios)


def unboosted_grip(physics):
    # In early departures the full-brake plateau never happens on gravel.
    # Below the static reference the exponent has no corner-load correction.
    factors=[]
    counts=[]
    for w in WHEELS:
        front=w in WHEELS[:2]
        ref=3185 if front else 2307
        values=[]
        for j,x in physics.items():
            z=float(x[w+'_tire_load_N'])
            if (122<=j<300 and 150<z<ref and x[w+'_surface']=='gravel' and x[w+'_road_grip']):
                cap=z*float(x[w+'_material_mu'])*(1.68 if front else 1.84)*1.45*1.1
                cap*=float(x[w+'_road_grip'])*max(.55,z/ref)**(-.1)
                values.append(float(x[w+'_limit_N'])/cap)
        require(len(values)>=5 and max(abs(v-1) for v in values)<.003,'Bypass limit mismatch')
        factors.append(median(values))
        counts.append(len(values))
    return factors,min(counts)


def measure(rows,driver,solver,late,off):
    ids=[i for i,x in enumerate(rows) if 272.0<=x['time']<=274.5]
    require(len(ids)==300,'Incorrect window')
    window=[rows[i] for i in ids]
    require(any(x["body_slip_deg"] is not None for x in window),"No valid slip in measurement window")
    m=features(window)
    require(all(x['body_slip_deg'] is not None or x['speed']<5 for x in window),'Missing moving slip')
    jump,i=max((x['speed']-y['speed'],i) for i,(x,y) in enumerate(zip(rows,rows[1:])))
    m['max_drop']=jump
    m['drop_s']=rows[i+1]['time']
    m['interrupted']=jump>2 and m['drop_s']<=274.5
    require(not m['missing'] or m['interrupted'],'Unexplained slip gap')
    m['min_valid_deg']=m['peak_deg']
    m.update(recovery(rows,m['peak_s']))
    m['counter_slip']=max(0,max(x['body_slip_deg'] for x in window if x['time']>=m['peak_s'] and x['body_slip_deg'] is not None))
    m['end_slip']=window[-1]['body_slip_deg']
    m['end_kmh']=window[-1]['speed']*3.6
    m['overshoot_at_speed']=max([0]+[x['body_slip_deg'] for x in rows if x['body_slip_deg'] is not None and
                                 x['time']>=m['peak_s'] and x['speed']>5])
    m['slip_rms']=None if m['missing'] else math.sqrt(mean(x['body_slip_deg']**2 for x in window))
    # Tie the wheel measurements to the chassis phase, not the cached HUD.
    steps=[int(driver[i]['physics_step'])+1 for i in ids]
    require(all(j in solver for j in steps),"Missing solver sample in measurement window")
    frames=[solver[j] for j in steps]
    checks=[force_check(x,1100) for x in frames]
    m['force_error']=max(a for a,b in checks)
    m['bar_error']=max(b for a,b in checks if b is not None)
    require(max(m['force_error'],m['bar_error'])<.05,'Force or bar residual')
    coeffs=[(infer(x,w),float(x[w+'_damper_m_s'] or 0)) for x in frames if not late or int(x['step'])>=292 for w in WHEELS[:2]]
    for name,sign in [('rebound',-1),('compression',1)]:
        measured=[v for v,s in coeffs if v is not None and sign*s>0]
        require(len(measured)>=12,'Not enough uncapped damping samples')
        m[name]=median(measured)
        m[name+'_n']=len(measured)
    m['factors'],m['factor_n']=unboosted_grip(solver) if off and not late else grip_factor(solver)
    m['first_soil']=next((v['time'] for v,x in zip(window,frames) if
                          any(x[w+'_surface']=='soil' for w in WHEELS)),None)
    m['turn_slip']=rows[170]['body_slip_deg']
    m['turn_yaw']=rows[170]['yaw_rate_deg_s']
    m['turn_kmh']=rows[170]['speed']*3.6
    m['both_pct']=100*mean(x['FL_clipped']==x['FR_clipped']=='1' for x in frames)
    m['both_first_s_pct']=100*mean(x['FL_clipped']==x['FR_clipped']=='1' for x in frames[:120])
    m['off_gravel_pct']=100*mean(any(x[w+'_surface']=='soil' for w in WHEELS) for x in frames)
    m['entry_slip']=window[0]['body_slip_deg']
    m['entry_yaw']=window[0]['yaw_rate_deg_s']
    m['peak_edge']=m['peak_s'] in [window[0]['time'],window[-1]['time']]
    for w in WHEELS[:2]:
        m[w+'_low_ms']=1000*sum(float(x[w+'_tire_load_N'])<500 for x in frames)/HZ
        m[w+'_unsupported_ms']=1000*sum(not int(x[w+'_contact']) for x in frames)/HZ
    m['either_low_ms']=1000*sum(min(float(x[w+'_tire_load_N']) for w in WHEELS[:2])<500 for x in frames)/HZ
    m['peak_step']=steps[next(i for i,x in enumerate(window) if x['time']==m['peak_s'])]
    m['peak_fr']=float(solver[m['peak_step']]['FR_tire_load_N'])
    m['right_avg_near_peak']=peak_load(solver,m['peak_step'])
    m['extreme_share_pct']=100*mean(min(float(x[w+'_tire_load_N']) for w in WHEELS[:2]) <
                    .1*sum(float(x[w+'_tire_load_N']) for w in WHEELS[:2]) for x in frames)
    trace=[[round(v['time'],5),v['body_slip_deg'],v['yaw_rate_deg_s'],float(x['FL_tire_load_N']),
            float(x['FR_tire_load_N']),float(x['road_steer_deg']),round(v['speed']*3.6,3),
            int(x['FL_clipped'])+int(x['FR_clipped']),int(x['step']),v['x_m'],v['y_m'],int(any(x[w+'_surface']=='soil' for w in WHEELS))] for v,x in zip(window,frames)]
    if m['interrupted']:
        # Keep raw pre-interruption values in the trace, exclude truncated slide scores.
        for key in ('peak_deg','peak_s','reversal_s','counter_slip','overshoot_at_speed',
                    'right_avg_near_peak','peak_fr','peak_step','slip_rms','moving_settled_s'):
            m[key]=None
    return m,trace


def audit_cell(batch,base,r,off,late,stock):
    code=label(r,off)
    case=load(base/'case.json')
    setup=load(base/'setup.json')
    control=commands(base)
    stamps=[]
    sessions=[]
    times=[]
    for i in (1,2,3):
        folder=batch/code/f'run-{i}'
        profile=validate_setup(folder,r,off)
        require(profile.get('lab_start_step')==(292 if late else None) and
                profile['setup']==setup and profile['active_car']=='670 HP','Wrong setup or timing')
        sessions.append(profile['session'])
        args=load(folder/'args.json')
        require(('-LabNoRallyGrip' in args)==off and '-LabFrontRebound='+str(r) in args,'Flags changed')
        rows,curve,first,shifts=audit(folder,case,control,setup)
        require(curve=='linear' and first and not shifts,'Input mismatch')
        stamp=hash_solver(folder)
        done=load(folder/'done.json')
        require(stamp==done['hash'],'Changed solver trace')
        stamps.append(stamp)
        times.append(done['seconds'])
        if i==1:
            primary=rows
            driver,solver,_,_=logframes(folder,len(rows))
        require(rows==primary,'Divergent driver logs')
    require(len(set(stamps))==1 and len(set(sessions))==3,'Each case needs three identical, independent launches')
    if r==100 and not off:
        require(stamps[0]==hash_solver(base/'run-1'),'Stock regression')
    if late:
        require(min(stock)==min(solver)==2 and all(solver[j]==stock[j] for j in range(2,292)),'Different approach before switch')
        if off or r!=100:
            require(any(solver[j]!=stock[j] for j in range(292,296)),'Missing switch')
    images={}
    folder=batch/code/'render'
    if folder.exists():
        require(load(folder/'done.json')['hash']==hash_solver(folder)==stamps[0],'Rendering divergence')
        images=verify_images(folder,TURN_SHOTS if late else SHOTS,driver)
    m,trace=measure(primary,driver,solver,late,off)
    return dict(code=code,level=r,off=off,metrics=m,trace=trace,solver_hash=stamps[0],
                sessions=sessions,seconds=times,images=images)


def interaction(cells,r,key):
    """Additional effect of removing the grip boosts at level r versus at 100%."""
    a,b,c,d=(cells[label(level,off)]['metrics'][key] for level,off in
             ((r,True),(r,False),(100,True),(100,False)))
    return None if None in (a,b,c,d) else (a-b)-(c-d)


def validate_effect(m,r,off,reference):
    require(abs(m['rebound']/reference['rebound']-r/100)<.005,'Rebound coefficient mismatch')
    require(abs(m['compression']/reference['compression']-1)<.005,'Compression changed')
    expected=[1.]*4 if off else [1.072,1.072,1.142,1.142]
    require(m['factor_n']>=5 and len(m['factors'])==4 and
            all(abs(a-b)<.003 for a,b in zip(m['factors'],expected)),'Missing gravel plateau or wrong limits')


def review(batch,base):
    study=load(batch/'study.json')
    require(study['case']==load(base/'case.json'),'Changed baseline')
    for file,key in [('commands.txt','commands'),('setup.json','setup'),('reference.csv','reference')]:
        require(digest(base/file)==study['case'][key],'Modified input '+file)
    late=study['build'].get('late',False)
    stock=logframes(base/'run-1',len(commands(base)))[1]
    cells={}
    for r,off in CELLS:
        item=audit_cell(batch,base,r,off,late,stock)
        cells[item['code']]=item
        validate_effect(item['metrics'],r,off,cells[label(100,False)]['metrics'])
    pairs={r:{key:interaction(cells,r,key) for key in
             ('peak_deg','reversal_s','FR_low_ms','either_low_ms','both_pct','overshoot_at_speed','slip_rms')}
           for r in LEVELS}
    results=dict(protocol=study,cells=cells,interaction=pairs)
    return results
