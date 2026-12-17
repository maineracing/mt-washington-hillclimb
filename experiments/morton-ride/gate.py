import json, sys
from drive import base, frames, lerp
from metrics import metrics
def points(out):
    q=metrics(out)
    rows=frames(out)
    def sample(t,k):return lerp(rows,'time_s',q['start']+t,k)
    return [sample(0,'speed_m_s')*3.6,sample(0,'route_m'),sample(0,'hill_offset_m'),sample(0,'yaw_deg'),sample(0,'yaw_rate_deg_s'),sample(0,'body_slip_deg'),sample(1.8,'speed_m_s')*3.6,sample(1.8,'hill_offset_m'),sample(2.5,'hill_offset_m'),sample(0,'gear'),q['zero'],q['early'],q['wide'],q['sync']]
if __name__=='__main__':
    print('Name km/h m offset yaw yawRate slip brakeSpeed line1.8 line2.5 gear unload slip peak syncError')
    for name in sys.argv[1:]:
        for out in sorted((base/name).iterdir()):
            if (out/'report.json').exists() and json.loads((out/'report.json').read_text(encoding='utf-8-sig'))['passed']:
                print(out.name,*map(lambda v:round(v,2),points(out)))
