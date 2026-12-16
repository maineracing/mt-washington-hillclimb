"""Event selection from measured 120 Hz frames. This module never drives Unreal."""
from compare import START, END, require, recovery, features
from run import HZ

NAMES = dict(entry='Slide onset',command='Steering input crosses zero',
             wheel='Front wheels cross zero',brake='Hard braking',peak='Peak negative slip',
             yaw='Rotation reverses',opposite='Opposite slide',settled='Stable at speed',
             stop='Near stop')


def detect(rows):
    indices = [i for i,x in enumerate(rows) if START<=x['time']<=END]
    require(indices and indices[0]>0 and rows[indices[0]]['time']-START<1/HZ+.0001
            and END-rows[indices[-1]]['time']<1/HZ+.0001,'Incomplete measurement window')
    window = [rows[i] for i in indices]
    require(all(x['body_slip_deg'] is not None for x in window),'Missing body slip in measurement window')
    metrics = features(window)
    events = {}
    def first(label, condition, start=indices[0], end=indices[-1]+1):
        for i in range(start,end):
            if condition(rows[i-1],rows[i]):
                events[label]=i
                return i
        return None
    first('entry',lambda a,b:a['body_slip_deg'] is not None and
          a['body_slip_deg']>-5>=b['body_slip_deg'] and b['speed']>5)
    for key,field in [('command','steer'),('wheel','road_steer_deg'),('yaw','yaw_rate_deg_s')]:
        first(key,lambda a,b:a[field]>0>=b[field])
    first('brake',lambda a,b:a['brake']<.9<=b['brake'])
    peak = min(indices,key=lambda i: rows[i]['body_slip_deg'])
    require(rows[peak]['body_slip_deg']<0,'No negative slide')
    events['peak']=peak
    first('opposite',lambda a,b:a['body_slip_deg'] is not None and b['body_slip_deg'] is not None
          and a['body_slip_deg']<5<=b['body_slip_deg'] and b['speed']>5,peak+1,len(rows))
    metrics.update(recovery(rows,rows[peak]['time']))
    for key,name in [('moving_settled_s','settled'),('slow_s','stop')]:
        if metrics[key] is not None:
            events[name]=next(i for i,x in enumerate(rows) if x['time']==metrics[key])
    metrics['wheel_response_s']=(metrics['wheel_zero']-metrics['command_zero']
        if metrics['wheel_zero'] is not None and metrics['command_zero'] is not None else None)
    metrics['end_kmh']=window[-1]['speed']*3.6
    metrics['end_slip']=window[-1]['body_slip_deg']
    return dict(sorted(events.items(),key=lambda p:p[1])),metrics


def delayed(text,t0):
    """Hold at the last right steering crest for 100 ms, shift only steering until saturation."""
    lines=text.splitlines()
    controls=[x.split(',') for x in lines[2:]]
    steer=[x[2] for x in controls]
    crest=max((i for i in range(len(controls)) if 271.75<=t0+i/HZ<=272.2),
              key=lambda i:float(steer[i]))
    shift=HZ//10
    require(float(steer[crest])>.25 and min(map(float,steer[crest:]))<=-.95,
            'Expected a positive steering crest and full correction')
    require(len(set(steer[-shift-1:]))==1,'End steering not held')
    for i in range(crest+1,len(controls)):
        controls[i][2]=steer[max(crest,i-shift)]
    edited='\n'.join(lines[:2]+[','.join(x) for x in controls])+'\n'
    return edited,next(i for i,r in enumerate(controls) if r[2]!=steer[i])
