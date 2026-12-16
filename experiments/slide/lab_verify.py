"""Cross-check the rendered viewport against driver and solver telemetry."""
import statistics
import struct
from pathlib import Path
from run import table, digest, WHEELS, HZ
from compare import require
from lab_events import detect, NAMES, delayed
from lab_case import load, save, sample, TITLES
from brake_pair import coast


def phase(driver, solver):
    """The driver presents the body and cached wheel outputs in different phases."""
    step=int(driver['physics_step'])
    body=solver[step+1]
    wheels=solver[step-1]
    def close(other,key,epsilon):
        require(abs(float(driver[key])-float(other[key]))<=epsilon,
                f'Unverified telemetry phase at step {step}, {key}')
    for key in ('x_m','y_m','z_m','vx_m_s','vy_m_s','vz_m_s','yaw_rate_deg_s'):
        close(body,key,.00055)
    close(wheels,'road_steer_deg',.00055)
    for w in WHEELS:
        # Driver rounds to 0.001 N and solver to 0.01 N, using separate float conversions.
        close(wheels,w+'_tire_load_N',.01)
    return step


def logframes(folder,n):
    report=load(folder/'report.json')
    require(report.get('capture_version')==1,'Rebuild private lab module')
    file,=[x for x in (folder/'Saved/Telemetry').glob('*.csv') if not x.name.endswith('.physics.csv')]
    physics=Path(str(file)+'.physics.csv')
    solver={int(x['step']):x for x in table(physics)}
    frames=[x for x in table(file) if x['venue']=='mini_rally' and float(x['time_s'])>=report['start_s']-.0001][:n]
    require(len(frames)==n,'Incomplete frame list')
    for row in frames:
        phase(row,solver)
    return frames,solver,file,physics


def verify_capture(item,driver,tick):
    require(item['tick']==tick and item['step']==int(driver['physics_step']),'Wrong capture step')
    require(abs(item['world_s']-float(driver['time_s']))<=.000055,'Wrong world clock')
    require(all(abs(item[k]-float(driver[k]))<=.000055 for k in ('x_m','y_m','z_m')),
            'Capture and telemetry positions differ')


def seal(folder):
    """Pin original screenshots and capture metadata on first successful audit."""
    manifest=folder/'captures.sha256.json'
    files=[folder/'report.json',*sorted(folder.glob('tick-*.png'))]
    hashes={file.name:digest(file) for file in files}
    if manifest.exists():
        require(load(manifest)==hashes,'Screenshot set or capture metadata changed')
    else:
        save(manifest,hashes)


def verify_images(folder,expected,frames):
    items=load(folder/'report.json')['captures']
    require([x['tick'] for x in items]==sorted(set(expected)),'Missing, extra or unordered captures')
    require(len({x['engine_frame']-x['tick'] for x in items})==1,'Skipped engine frames')
    images={}
    for x in items:
        tick=x['tick']
        verify_capture(x,frames[tick],tick)
        file=folder/f'tick-{tick:04d}.png'
        buf=file.read_bytes()
        require(buf.startswith(b'\x89PNG\r\n\x1a\n') and buf[-8:-4]==b'IEND' and
                struct.unpack('>II',buf[16:24])==(1280,720),'Invalid 720p screenshot')
        images[tick]=dict(path=file.relative_to(folder.parent.parent).as_posix(),
                          sha256=digest(file),**x)
    require(len(list(folder.glob("tick-*.png")))==len(items),"Unexpected screenshot files")
    seal(folder)
    return images


def verify_plan(root,name):
    p=root/name
    baseline=load(root/'control/case.json')
    case=load(p/'case.json')
    for key in ('module','baseline','hz','hold','source','metadata','overlay','setup','end'):
        require(case[key]==baseline[key],'Different build or input '+key)
    require(case['hz']==HZ and not case['hold'],'Wrong sampling protocol')
    if name in ('coast','delayed'):
        text=(root/'control/commands.txt').read_text()
        expected,index=coast(text) if name=='coast' else delayed(text,baseline['start'])
        require(case['reference']==baseline['reference'] and case['start']==baseline['start']
                and case['first_changed_tick']==index and (p/'commands.txt').read_text()==expected,
                'Unmatched input plan')
        return index
    return None


def analyze(root,name,render=None):
    p=root/name
    case=load(p/'case.json')
    index=verify_plan(root,name)
    for file,key in [('commands.txt','commands'),('reference.csv','reference'),('setup.json','setup')]:
        require(digest(p/file)==case[key],'Altered fixture '+file)
    rows=sample(p,'run-1')
    events,metrics=detect(rows)
    if index is not None:
        require(sample(root/'control','run-1')[:index]==rows[:index],'Different entry before input edit')
    frames,solver,driverfile,physicsfile=logframes(p/'run-1',len(rows))
    def verify(run,graphics):
        folder=p/run
        args=load(folder/'args.json')
        require(('-nullrhi' not in args)==graphics and ('-RenderOffscreen' in args)==graphics,
                'Unexpected rendering mode')
        if run!='run-1':
            require(sample(p,run)==rows,'Measured trajectory differs in '+run)
            other,ph,_,_=logframes(folder,len(rows))
            require(frames==other and ph==solver,'Driver or solver log differs in '+run)
        return load(folder/'elapsed.json')['process_seconds']
    elapsed=[verify('run-'+str(i),False) for i in (1,2,3)]
    render_time=verify(render,True) if render else None
    images=verify_images(p/render,events.values(),frames) if render else {}
    gallery=[]
    for key,tick in events.items():
        row=rows[tick]
        driver=frames[tick]
        step=int(driver['physics_step'])
        tire=solver[step-1]
        tires=[]
        for w in WHEELS:
            tires.append(dict(wheel=w,surface=tire[w+'_surface'],load=float(tire[w+'_tire_load_N']),
                              abs=int(tire[w+'_abs']),brake=float(tire[w+'_brake_Nm']),
                              slip=float(tire[w+'_slip_deg']) if tire[w+'_slip_deg'] else None))
        gallery.append(dict(key=key,label=NAMES[key],tick=tick,session_s=row['time'],
            driver_s=float(driver['time_s']),step=step,body_step=step+1,wheel_step=step-1,
            image=images.get(tick),tires=tires,values=row))
    summary=load(p/'summary.json')
    require(summary['repeatable'] and len(summary['runs'])==3,'Missing three-run audit')
    result=dict(name=name,title=TITLES[name],metrics=metrics,events=gallery,frames=len(rows),
                matches=summary['matches_drive'] if index is None else None,
                measured_s=elapsed,median_s=statistics.median(elapsed),render_s=render_time,
                changed=index,images=len(images),driver=driverfile.relative_to(root).as_posix(),
                solver=physicsfile.relative_to(root).as_posix(),revision=case['source_revision'],
                baseline=case['baseline'],module=case['module'],source=case['source'])
    # Each frame in the chart comes from the measured control or intervention, never the PNG.
    result['trace']=[[round(x['time'],5),x['steer'],x['road_steer_deg'],x['yaw_rate_deg_s'],
                      x['body_slip_deg'],x['brake'],round(x['speed']*3.6,3)] for x in rows]
    return result
