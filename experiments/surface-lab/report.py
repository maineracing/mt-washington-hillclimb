"""Generate a portable report from the actual packaged-game runs."""
import csv,json,math,statistics,sys
from pathlib import Path
here=Path(__file__).resolve().parent
base=Path.home()/'VehicleLabExperiments/local/surfaces'
labels=['Pavement','Gravel','Soil','75% gravel · 25% soil','50% gravel · 50% soil','25% gravel · 75% soil','50% pavement · 50% gravel','Damp gravel','Wet gravel','Pavement left · wet gravel right','Wet gravel left · pavement right','40 m transitions','Patchy gravel and soil']
tires=['Racing','Street','Dirt']
tests=['surfaces','surfacepower','surfaceturn']
def get(series,test):
    d=json.loads((base/series/test/'report.json').read_text(encoding='utf-8-sig'))
    assert d['test']==test.split('-')[0] and d['passed'],(test,series)
    return d
def measure(series):
    stop,power,turn=[get(series,t) for t in tests]
    result=[]
    for l,label in enumerate(labels):
        line=[]
        for t in tires:
            key=f'{l+1:02}_{t}_'
            def field(src,k):
                value=src[key+k]
                assert math.isfinite(value)
                return value
            assert abs(field(power,'entry_m_s'))<.5 and abs(field(turn,'entry_m_s')-14.5)<1
            assert abs(field(power,'s')-2.5)<.04 and abs(field(turn,'s')-.8)<.04
            row=[field(stop,'m'),field(power,'speed_kmh'),field(stop,'yaw'),field(stop,'slip_m_s'),field(power,'slip_m_s'),field(turn,'yaw'),field(turn,'slip_deg')]
            assert 1<row[0]<50 and 0<row[1]<175,(key,row)
            line.append(row)
        result.append(line)
    return result
def main(runs):
    assert runs
    raw=[measure(s) for s in runs]
    rows=[[[statistics.median(r[l][t][m] for r in raw) for m in range(7)] for t in range(3)] for l in range(len(labels))]
    with (base/'Tire comparison.csv').open('w',encoding='utf-8-sig',newline='') as f:
        w=csv.writer(f)
        w.writerow(['run','lane','surface','tire','brake_m','launch_kmh','brake_yaw_deg','brake_slip_m_s','launch_slip_m_s','turn_yaw_deg','turn_peak_tire_deg'])
        for series,run in zip(runs,raw):
            for l,line in enumerate(run):
                for t,row in enumerate(line):w.writerow([series,l+1,labels[l],tires[t],*row])
    for l,label in enumerate(labels):
        print(l+1,label,' '.join(f'{p[0]:.2f}' for p in rows[l]),'yaw',' '.join(f'{p[2]:+.1f}' for p in rows[l]))
    html=(here/'comparison.html').read_text(encoding='utf-8-sig')
    (base/'Tire comparison.html').write_text(html.replace('/*DATA*/',json.dumps([labels,tires,rows,raw],allow_nan=False).replace('<',r'\u003c')),encoding='utf-8')
    print('Max spread in braking distance (m)',max(max(v)-min(v) for l in range(len(labels)) for t in range(3) for v in [[r[l][t][0] for r in raw]]))
    assert rows[0][0][0]<rows[0][2][0] and rows[1][0][0]>rows[1][2][0]
    for t in range(3):
        assert rows[1][t][0]<rows[8][t][0]
        assert rows[9][t][2]*rows[10][t][2]<0
    print('PASS tire crossover, wet braking and mirrored split yaw')
if __name__=='__main__':main(sys.argv[1:])
