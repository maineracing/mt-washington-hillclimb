"""Synthetic checks of the lab's timing, event selection and image binding."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from lab_events import detect, delayed
from lab_verify import verify_capture, verify_images, phase, seal
from run import HZ, WHEELS


def rows():
    data=[]
    for i in range(400):
        data.append(dict(time=271.9+i/HZ,steer=(40-i)/400,road_steer_deg=(41-i)/15,
                         yaw_rate_deg_s=30 if i<90 else -4,brake=float(i>=50),
                         body_slip_deg=-max(0,25-abs(i-70)),speed=12.))
    return data


class LabTiming(unittest.TestCase):
    def test_first_frames_and_moving_recovery(self):
        r=rows()
        events,m=detect(r)
        self.assertEqual(events,dict(command=40,wheel=41,entry=50,brake=50,peak=70,yaw=90,settled=91))
        self.assertAlmostEqual(m['wheel_response_s'],1/HZ)
        self.assertEqual(len(set(events.values())),6)
        for x in r[92:]:
            x['speed']=.4
        events,_=detect(r)
        self.assertNotIn('settled',events)
        self.assertEqual(events['stop'],92)
        r[55]['body_slip_deg']=None
        with self.assertRaises(ValueError):
            detect(r)

    def test_steering_only_with_exact_delay(self):
        controls=['.1,.3,'+str(max(-1,1-abs(i-60)/50)) for i in range(300)]
        text='slide-v1-120hz\nseed\n'+'\n'.join(controls)+'\n'
        changed,first=delayed(text,271.5)
        after=changed.splitlines()[2:]
        self.assertEqual(after[:first],controls[:first])
        self.assertEqual(first,61)
        self.assertEqual(after[72:],controls[60:-12])
        self.assertTrue(all(x.startswith('.1,.3,') for x in after))
        self.assertEqual(len(after),len(controls))

    def test_capture_requires_world_clock_step_and_position(self):
        row=dict(physics_step='130',time_s='1.1000',x_m='1',y_m='2',z_m='3')
        shot=dict(tick=9,step=130,world_s=1.100001,x_m=1.,y_m=2.,z_m=3.)
        verify_capture(shot,row,9)
        for key,val in [('tick',10),('step',129),('world_s',1.10833),('x_m',1.002)]:
            with self.subTest(key=key),self.assertRaises(ValueError):
                verify_capture(dict(shot,**{key:val}),row,9)

    def test_missing_frame_and_changed_image(self):
        with TemporaryDirectory() as temp:
            f=Path(temp)
            (f/'report.json').write_text(json.dumps({'captures':[]}))
            with self.assertRaises(ValueError):
                verify_images(f,[1],[])
            (f/'tick-0001.png').write_bytes(b'first')
            seal(f)
            seal(f)
            (f/'tick-0001.png').write_bytes(b'another')
            with self.assertRaises(ValueError):
                seal(f)

    def test_body_and_wheel_phases_are_distinct(self):
        body=dict.fromkeys(('x_m','y_m','z_m','vx_m_s','vy_m_s','vz_m_s','yaw_rate_deg_s'),'0.5')
        wheels={w+'_tire_load_N':'100' for w in WHEELS}
        wheels['road_steer_deg']='2'
        d=dict(body,physics_step='7',**wheels)
        solver={6:wheels,7:d,8:body}
        self.assertEqual(phase(d,solver),7)
        for k in ['x_m','road_steer_deg','FL_tire_load_N']:
            with self.subTest(key=k),self.assertRaises(ValueError):
                phase(dict(d,**{k:'5'}),solver)


if __name__=='__main__':
    unittest.main()
