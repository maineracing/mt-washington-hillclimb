"""Self-contained, local SVG. Each trace retains its own sampling times."""
from html import escape
import math


def plot(path,reference,runs,summary,paired=False):
    ink='#ebf3ff'
    muted='#acc1d2'
    aqua='#63e6c1'
    amber='#ffba70'
    width,height=1160,1020
    t0,te=reference[0]['time'],reference[-1]['time']
    page=[f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" width="{width}" height="{height}">',
          '<style>text{font-family:Segoe UI,Arial,sans-serif;font-size:15px}</style>',
          '<rect width="100%" height="100%" fill="#0b1420"/>']
    def label(x,y,text,color=ink,size=15,anchor='start'):
        page.append(f'<text x="{x}" y="{y}" fill="{color}" text-anchor="{anchor}" style="font-size:{size}px">{escape(str(text))}</text>')
    def line(x,y,u,v,color='#304258'):
        page.append(f'<path d="M{x} {y} L{u} {v}" stroke="{color}" fill="none"/>')
    def sx(t):
        return 194+930*(t-t0)/(te-t0)
    def verdict(val):
        return 'pass' if val else ('fail' if val is False else 'not tested')
    first=summary['runs'][0]
    label(34,45,'Mini Rally   /   Lap 4   /   Steering and slide recovery',ink,26)
    label(34,79,'Hard braking   ·   120 Hz' if paired else 'Recorded drive   ·   20 Hz',aqua,17)
    label(343,79,'Coasting   ·   120 Hz' if paired else f"Replay   ·   {len(runs)} × 120 Hz   ·   {first['curve']} steering",amber,17)
    label(1124,79,'Shaded window   272.0 – 274.5 s',muted,15,'end')
    label(34,113,'Simulated controls   /   Same steering and throttle   /   Three trials each' if paired else "Repeatability   "+verdict(summary['repeatable'])+"       /       Agreement with drive   "+verdict(summary['matches_drive']),ink,17)
    label(1124,113,path.name,muted,14,'end')
    bands=[('steer','Steering input','fraction',1),('road_steer_deg','Road wheels','degrees',35),
           ('yaw_rate_deg_s','Yaw rate','degrees / s',90),('body_slip_deg','Body slip','degrees',40),
           ('brake','Brake pedal','fraction',1),('speed','Speed','km/h',90)]
    for j,(k,title,unit,lim) in enumerate(bands):
        top=146+j*132
        factor=3.6 if k=='speed' else 1
        high=max(lim,max(abs(row[k] or 0)*factor for rows in [reference]+runs for row in rows))
        low=0 if k in ('brake','speed') else -high
        def sy(x):
            return top+104*(high-x)/(high-low)
        label(33,top+36,title,ink,17)
        label(33,top+60,unit,muted)
        label(182,top+6,f'{high:.0f}',muted,13,'end')
        label(182,top+105,f'{low:.0f}',muted,13,'end')
        page.append(f'<rect x="{sx(272)}" y="{top}" width="{sx(274.5)-sx(272)}" height="104" fill="#192d40"/>')
        for sec in range(math.ceil(t0),math.ceil(te)):
            x=sx(sec)
            line(x,top,x,top+104)
            if j==len(bands)-1:
                label(x,top+128,str(sec),muted,14,'middle')
        line(194,sy(0),1124,sy(0),'#506784')
        for rows,color in [(q,amber) for q in runs]+[(reference,aqua)]:
            d=[]
            move=True
            for row in rows:
                if row[k] is None:
                    move=True
                    continue
                d.append(('M' if move else 'L')+f"{sx(row['time']):.2f} {sy(row[k]*factor):.2f}")
                move=False
            stroke='stroke-dasharray="6 4"' if color==aqua else ''
            page.append(f'<path d="{" ".join(d)}" stroke="{color}" stroke-width="2.3" {stroke} fill="none"/>')
    label(194,968,'Original session clock (s)   ·   No time shift after initialization. Missing slip is left blank.',muted)
    label(194,997,'Short approach. Both cases use first gear. Only the final brake application changes.' if paired else 'Replay starts on a fresh surface. Differences include unrecorded state and input sampling.',muted)
    (path/('brake-pair.svg' if paired else 'comparison.svg')).write_text('\n'.join(page+['</svg>']),encoding='utf8')
