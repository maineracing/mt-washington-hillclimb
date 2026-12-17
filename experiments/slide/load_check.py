"""Tests of suspension support, tire force limits and conditional steering response."""
from pathlib import Path
from statistics import mean
import json
import math
from run import HZ, WHEELS, table, digest
from lab_case import load, save
from lab_events import detect
from lab_verify import logframes, verify_plan
from compare import audit, require
from load_run import pulse

PAD_SPEEDS=(45,50,55)
EXPERIMENTS=('no-bar','pulse-peak','pulse-return')
CIRCLES=tuple(f'circle-{v}-{side}' for v in PAD_SPEEDS for side in ('left','right'))
FRONT=WHEELS[:2]


def peak_load(solver, step):
    # A partial window would change the meaning of the 250 ms average.
    indices = range(step-15, step+15)
    require(all(i in solver for i in indices), "Incomplete 250 ms peak load window")
    return mean(float(solver[i]['FR_tire_load_N']) for i in indices)


def bar_force(left,right,k,pre_l,pre_r):
    return max(-pre_l,min(pre_r,(left-right)*.01*k))


def transfer(loads,sign):
    fl,fr,rl,rr=loads
    return sign*(fl-fr)/2, sign*(rl-rr)/2


def force_check(x,k):
    # Read signed tire-frame forces on the same pre-integration solver row.
    excess=0.
    for w in FRONT:
        z=float(x[w+'_tire_load_N'])
        force=math.hypot(float(x[w+'_fx_N']),float(x[w+'_fy_N']))
        cap=float(x[w+'_limit_N'])
        require(math.isfinite(z+force+cap) and min(z,cap)>=0,'Nonfinite or negative load or limit')
        if not int(x[w+'_contact']):
            require(z==0 and force==0,'Unloaded wheel produces force')
        excess=max(excess,force-cap)
    if not all(int(x[w+'_trace_hit']) for w in FRONT):
        return excess,None
    pre=[float(x[w+'_pre_bar_N']) for w in FRONT]
    travel=[float(x[w+'_trace_compression_cm']) for w in FRONT]
    bar=bar_force(*travel,k,*pre)
    l,r=[float(x[w+'_tire_load_N']) for w in FRONT]
    return excess,max(abs(l-pre[0]-bar),abs(r-pre[1]+bar),abs(l+r-sum(pre)))


def repeats(path,base,meta,bar=1100,pad=False):
    hashes=[]
    setup=load(base/'setup.json')
    profiles=[]
    for i in range(1,4):
        d=path/f'run-{i}'
        if path.name in EXPERIMENTS+CIRCLES:
            require(load(d/'inputs.json')==meta,'Changed original fixture')
        args=load(d/'args.json')
        require('-nullrhi' in args and '-FPS=120' in args and
                ('-HillNoFrontBar' in args)==(bar==0),'Unexpected test arguments')
        file,=(d/'Saved/Telemetry').glob('*.physics.csv')
        profile=json.loads(Path(str(file).replace('.physics.csv','.setups.jsonl')).read_text(encoding='utf8').splitlines()[-1])
        require(profile['active_car']=='670 HP' and profile['setup']==setup and
                profile['front_bar_n_m']==bar and profile['compliant_suspension'] and
                profile['venue']==('dynamics_pad' if pad else 'mini_rally') and
                abs(profile['nominal_rear_share']-(.55 if pad else .65))<1e-5,'Changed conditions')
        profiles.append(profile)
        hashes.append(digest(file))
    require(len(set(hashes))==1 and len({m['session'] for m in profiles})==3,
            'Need three distinct, identical solver captures')
    return profiles[0],hashes[0]


def follow_roll(x):
    # Flat course only. Project each wheel's friction vector into the
    # horizontal vehicle-right direction as in Chaos' ground basis.
    total=0.
    for w in WHEELS:
        steer=math.radians(float(x[w+'_steer_deg']))
        total+=float(x[w+'_fx_N'])*math.sin(steer)+float(x[w+'_fy_N'])*math.cos(steer)
    return total*math.cos(math.radians(float(x['roll_deg'])))


def limit_ratio(x,w):
    # In this full-brake state CornerResponse is zero. Calculate the
    # remaining factor over the unblended dry gravel model.
    front=w in FRONT
    load=float(x[w+'_tire_load_N'])
    require(load>0 and x[w+'_surface']=='gravel' and float(x['brake'])==1.,'Expected loaded gravel')
    sensitivity=max(.55,min(2.5,load/(3185 if front else 2307)))**(-.1)
    unscaled=load*float(x[w+'_material_mu'])*(1.68 if front else 1.84)*1.45
    return float(x[w+'_limit_N'])/(unscaled*float(x[w+'_road_grip'])*1.1*sensitivity)


def circle(path,base,meta):
    _,speed,side=path.name.split('-')
    sign=1 if side=='right' else -1
    profile,checksum=repeats(path,base,meta,pad=True)
    reports=[load(path/f'run-{i}/report.json') for i in range(1,4)]
    require(len({r['run_id'] for r in reports})==3 and len({r['samples_digest_md5'] for r in reports})==1,
            'Circle repeats differ')
    for r in reports:
        c=r['conditions']
        m=r['metrics']
        require(r['test']=='skidpad_race' and r['protocol']=='race_circle_v1'
                and c['turn_sign']==sign and c['course']['target_speed_kmh']==int(speed)
                and c['course']['radius_m']==25 and c['flat_corridor_verified']
                and m['measured_lap_completed'] and m['sampling_valid']
                and r['passed']==reports[0]['passed'],'Incomplete or mismatched lap')
    d=path/'run-1'
    sample=table(next((d/'Saved/Experiments').glob('*.skidpad.csv')))
    phy=table(next((d/'Saved/Telemetry').glob('*.physics.csv')))
    require(all(not int(x['dropped']) and abs(float(x['dt_s'])-1/HZ)<1e-6 and
                int(x['step'])==i+int(phy[0]['step']) for i,x in enumerate(phy)),'Circle solver clock')
    # Same time range for mean chassis-root height only. Load means are from
    # the skidpad protocol's own measured lap, after the warm-up lap.
    lap=phy[-len(sample):]
    require(len(sample)==m['sample_count'] and len(lap)==len(sample)
            and all(abs(float(x['simulation_time_s'])-float(y['time_s']))<.001 for x,y in zip(sample,lap)),
            'Circle clock mismatch')
    require(all(x[w+'_surface']==('paved' if int(x[w+'_contact']) else 'air')
                for x in lap for w in WHEELS),'Mixed surface')
    air=sum(not int(x[w+'_contact']) for x in lap for w in WHEELS)
    require(not r['passed'] or air==0,'Unexpected loss of support on accepted lap')
    params=profile['setup']['parameters']
    mass=params['mass_kg']
    weight=c['gravity_m_s2']*mass
    track=c['driver_parameters']['native_steering_layout_y_cm']*.01
    require(abs(track-1.85)<.001 and params['cg_right_cm']==0,'Unexpected layout')
    # Chassis-local Z is relative to the root. Project the COM offset to world Z.
    def height(x):
        pitch,roll=(math.radians(float(x[k])) for k in ('pitch_deg','roll_deg'))
        fore=(-131.5+267.5*params['front_weight_fraction'])*.01
        return (float(x['z_m'])-c['course']['surface_height_m']+fore*math.sin(pitch)
                + params['cg_height_cm']*.01*math.cos(pitch)*math.cos(roll))
    h=mean(map(height,lap))
    loads=[mean(float(s[w+'_tire_load_N']) for s in sample) for w in WHEELS]
    require(max(abs(a-b) for a,b in zip(loads,m['corner_load_mean_n']))<.1,'Mismatched load means')
    front,rear=transfer(loads,sign)
    acc=m['lateral_acceleration_inward_mean_m_s2']
    ideal=mass*acc*h/track
    down=mean(.5*1.225*float(x['speed_m_s'])**2*profile['downforce_area_m2'] for x in lap)
    static=m['static_corner_loads_n']
    static_error=abs(sum(static)/weight-1)
    front_error=abs(sum(static[:2])/sum(static)-params['front_weight_fraction'])
    vertical_error=abs(sum(loads)/(weight+down)-1)
    error=(front+rear)/ideal-1
    # Additional engineering diagnostic. Tilted body-up suspension forces
    # act outward, requiring more inward friction at steady state.
    friction=sign*mean(map(follow_roll,lap))
    corrected=mass*acc-sign*weight*math.tan(math.radians(m['roll_excursion_mean_deg']))
    return dict(lateral_n=friction,inertia_n=mass*acc,tilted_n=corrected,
        tilted_error=(front+rear)*track/(corrected*h)-1,roll=m['roll_excursion_mean_deg'],
        speed=int(speed),side=side,unsupported_wheel_ticks=air,id=reports[0]['run_id'],accepted=r['passed'],
        checksum=checksum,static_n=static,static_error=static_error,front_error=front_error,
        vertical_error=vertical_error,height_m=h,track_m=track,acc=acc,loads=loads,
        front_n=front,rear_n=rear,observed_n=front+rear,ideal_n=ideal,error=error,
        yaw_sd=m['yaw_rate_std_deg_s'],ay_sd=m['lateral_acceleration_std_m_s2'],
        steer=m['front_roadwheel_angle_inward_mean_deg'],steer_sd=m['front_roadwheel_angle_std_deg'],
        limited_s=m['driver_radius_correction_saturated_s'],valid=m['steady_state_valid'],
        consistent=(static_error<=.01 and front_error<=.01 and vertical_error<=.02 and
                    min(front,rear)>0 and abs(error)<=.1) if r['passed'] else None)


def series_info(path,base,meta):
    name=path.name
    k=0 if name=='no-bar' else 1100
    profile,checksum=repeats(path,base,meta,k)
    if name in EXPERIMENTS:
        p=base
    else:
        p=path
        verify_plan(path.parent,name)
    case=load(p/'case.json')
    for f,key in [('commands.txt','commands'),('setup.json','setup'),('reference.csv','reference')]:
        require(digest(p/f)==case[key],'Changed recorded input')
    expected=(p/'commands.txt').read_text()
    if name.startswith('pulse-'):
        expected=pulse(expected,name)
    inputs=[list(map(float,x.split(','))) for x in expected.splitlines()[2:]]
    for i in range(1,4):
        out=path/f'run-{i}'
        if name.startswith('pulse-'):
            require((out/'commands.txt').read_text()==expected,'Incorrect steering pulse')
        rows,curve,first,shifts=audit(out,case,inputs,profile['setup'])
        require(first and curve=='linear' and not shifts,'Control mode changed')
        if i==1:
            reference=rows
        require(rows==reference,'Driver repeats differ')
    events,measures=detect(rows)
    drivers,solver,_,_=logframes(path/'run-1',len(rows))
    def step(i):
        return int(drivers[i]['physics_step'])+1
    peak=step(events['peak'])
    frames=[step(i) for i,x in enumerate(rows) if 272<=x['time']<=274.5]
    require(all(j in solver for j in frames) and peak-2 in solver,"Missing solver sample near peak")
    records=[solver[j] for j in frames]
    checks=[force_check(x,k) for x in records]
    require(max(a for a,b in checks)<.05 and max(b for a,b in checks if b is not None)<.05,
            'Combined force or bar balance violated')
    def trace(j):
        x=solver[j]
        return [round(case['start']+(j-step(0))/HZ,6),j]+[float(x[f]) if x[f] else None for f in
            ('FL_tire_load_N','FR_tire_load_N','FL_fy_N','FR_fy_N','road_steer_deg','yaw_rate_deg_s',
             'body_slip_deg','FL_clipped','FR_clipped','FR_contact','FR_trace_hit','FR_pre_bar_N')]
    def detail(j):
        x=solver[j]
        return dict(step=j,loads=[float(x[w+'_tire_load_N']) for w in WHEELS],
            pre=[float(x[w+'_pre_bar_N']) if x[w+'_pre_bar_N'] else None for w in FRONT],clipped=[int(x[w+'_clipped']) for w in FRONT],
            fy=[float(x[w+'_fy_N']) for w in FRONT],caps=[float(x[w+'_limit_N']) for w in FRONT],
            fr_mean_250ms=peak_load(solver,j),
            fr_speed=float(x['FR_damper_m_s']) if x['FR_damper_m_s'] else None,
            compression_cm=[float(x[w+'_trace_compression_cm']) if x[w+'_trace_compression_cm'] else None for w in FRONT])
    gap=[j for j in frames if solver[j]['FR_contact']=='0']
    result=dict(name=name,checksum=checksum,metrics=measures,peak=detail(peak),
        display=detail(peak-2),trace=[trace(i) for i in frames],
        fr_low=sum(float(x['FR_tire_load_N'])<500 for x in records),fr_zero_steps=gap,
        fr_ray_missed=sum(solver[j]['FR_trace_hit']=='0' for j in gap),
        front_clipped=sum(x['FL_clipped']==x['FR_clipped']=='1' for x in records),
        cap_excess=max(a for a,b in checks),bar_error=max(b for a,b in checks if b is not None))
    if name=='control':
        # Preserve both phases of the image that prompted this test.
        i=peak-2
        x=solver[i]
        require(profile['setup']['dirt_balance']=='Sport' and abs(profile['load_exponent']-.1)<1e-6
                and profile['setup']['parameters']['tire_grip_multiplier']==1,'Different tire map')
        result['gravel_factors']={w:limit_ratio(x,w) for w in WHEELS}
        result['previous_steer']=float(solver[i-1]['FL_steer_deg'])
        result['previous_rear_angle']=mean(abs(float(solver[i-1][w+'_slip_deg'])) for w in WHEELS[2:])
        right_cm=float(x['FR_trace_compression_cm'])
        tender=profile['extra_droop_cm']
        fraction=min(1,right_cm/(tender+profile['spring_transition_cm']))
        spring=profile['setup']['parameters']['front_spring_n_m']*(right_cm-tender*fraction)*.01
        result['fr_components_n']=[spring,float(x['FR_pre_bar_N'])-spring,
                                   float(x['FR_tire_load_N'])-float(x['FR_pre_bar_N'])]
    return result,solver


def probe(original,edited):
    require(original.keys()==edited.keys(),'Unequal solver clocks')
    first=next(i for i in original if original[i]!=edited[i])
    require(original[first]['steer']!=edited[first]['steer'],'States diverged before steering')
    end=first+12
    def delta(key):
        return float(edited[end][key])-float(original[end][key])
    window=[original[i] for i in range(first,end)]
    require(all(r['FL_surface']==r['FR_surface']=='gravel' and float(r['brake'])==1.
                for s in (original,edited) for r in [s[i] for i in range(first,end+1)]),'Probe on unmatched surfaces or pedals')
    return dict(step=first,steer=delta('road_steer_deg'),yaw=delta('yaw_rate_deg_s'),
                slip=delta('body_slip_deg'),fr=mean(float(x['FR_tire_load_N']) for x in window),
                both=sum(x['FL_clipped']==x['FR_clipped']=='1' for x in window))


def analyze(batch,lab):
    base=lab/'control'
    meta=load(base/'case.json')
    circles=[circle(batch/n,base,meta) for n in CIRCLES]
    for left,right in zip(circles[::2],circles[1::2]):
        mirror=max(abs(a-b) for a,b in zip(left['loads'],[right['loads'][i] for i in (1,0,3,2)]))
        for row in (left,right):
            row['mirror_n']=mirror
            if row['consistent'] is not None:
                row['consistent'] &= mirror<=50 and right['accepted'] and left['accepted']
    cases={}
    gallery=load(lab/('lab.json' if (lab/'lab.json').exists() else 'measurements.json'))
    for n in ('control','delayed','coast',*EXPERIMENTS):
        item,solver=series_info((batch if n in EXPERIMENTS else lab)/n,base,meta)
        if n=='control':
            original=solver
            control=next(c for c in gallery['cases'] if c['name']=='control')
            e=next(x for x in control['events'] if x['key']=='peak')
            require(e['wheel_step']==item['display']['step'] and e['body_step']==item['peak']['step']
                    and all(a['load']==b for a,b in zip(e['tires'],item['display']['loads'])),
                    'Screenshot phase mismatch')
        if n.startswith('pulse-'):
            item['probe']=probe(original,solver)
        cases[n]=item
    result=dict(circles=circles,cases=cases,baseline=meta)
    save(batch/'results.json',result)
    return result
