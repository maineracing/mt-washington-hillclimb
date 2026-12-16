from pathlib import Path
import csv,sys,json
from drive import frames,base,read,lerp
def clip(p,lo,hi):return min(hi,max(p,lo))
def calc(rows,start,stop=4.0):
    times=[float(r['time_s']) for r in rows]
    pairs=[(r,t-start,clip(z-t,0.,.1)) for r,t,z in zip(rows,times,times[1:]) if start<=t<=start+stop]
    assert len(pairs)>10
    def v(r,k):return float(r[k] or 0)
    def light(r):return min(v(r,w+'_tire_load_N') for w in ['RL','RR'])
    def both(r):return all(r[w+'_contact']=='1' for w in ('RL','RR'))
    def slip(r):return abs(v(r,'body_slip_deg'))
    def y(r):return abs(v(r,'hill_offset_m'))
    def peak(f,a=0,b=stop):return max(f(r) for r,t,dt in pairs if a<=t<b)
    def dur(f,a=0,b=stop):return sum(dt for r,t,dt in pairs if a<=t<b and f(r))
    def at(t,k):return lerp(rows,'time_s',start+t,k)
    settled=None
    for i,(r,t,dt) in enumerate(pairs):
        if t<2.2 or t+.5>pairs[-1][1]:continue
        if all(slip(q)<3 and y(q)<2 and both(q) for q,s,_ in pairs[i:] if s<=t+.5):
            settled=t-2.2;break
    d=dict(gate=3.6*at(0,'speed_m_s'),brake=3.6*at(1.8,'speed_m_s'),
        minLine=min(v(r,'hill_offset_m') for r,t,dt in pairs if t<2.5),
        right=max(v(r,'hill_offset_m') for r,t,dt in pairs),wide=peak(y),slip=peak(slip),early=peak(slip,0,2.7),
        yaw=peak(lambda r:abs(v(r,'yaw_rate_deg_s'))),roll=peak(lambda r:abs(v(r,'roll_deg'))),
        zero=dur(lambda r:light(r)<1,0,2.85),light=dur(lambda r:light(r)<500,0,2.85),
        air=dur(lambda r:not both(r)),outside=dur(lambda r:any(r[w+'_surface']=='soil' for w in ('FL','FR','RL','RR'))),
        end=3.6*at(stop,'speed_m_s'),distance=at(stop,'route_m'),settled=settled)
    return {k:round(v,3) if v!=None else None for k,v in d.items()}
def metrics(out):
    d=json.loads((out/'report.json').read_text(encoding='utf-8-sig'))
    assert d['passed']
    rows=frames(out)
    script=list(csv.reader((out/'Saved/driver.csv').read_text().splitlines()))[2:]
    # Match the command stream, allowing a constant offset between game and log clocks.
    def cost(i):
        return sum(abs(float(r[k])-float(val)) for r,u in zip(rows[i:i+110],script) if float(u[0])>=0 for k,val in zip(['throttle','brake','steer'],u))
    i=min(range(0,len(rows)-130),key=cost)
    start=float(rows[i]['time_s'])
    result=calc(rows,start,5.8)
    result.update(sync=round(cost(i),3),start=start)
    return result
if __name__=='__main__':
    for group in sys.argv[1:]:
        output={}
        for folder in sorted((base/group).iterdir()):
            if (folder/'report.json').exists() and json.loads((folder/'report.json').read_text(encoding='utf-8-sig'))['passed']:output[folder.name]=metrics(folder)
        (base/group/'summary.json').write_text(json.dumps(output,indent=1))
        fields='gate brake minLine right wide early slip yaw roll zero light air outside end distance settled sync'.split()
        print(group,*fields)
        for n,d in output.items():
            print(n,*[round(d[k],2) if d[k]!=None else '-' for k in fields])
