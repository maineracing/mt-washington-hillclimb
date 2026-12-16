"""Synthetic tests only. No game, driver log or private setup required."""
import unittest
from unittest.mock import patch
from pathlib import Path
from regression import regression

from run import generate, STATE, WHEELS
from compare import entry_diagnostics, recovery, features, fidelity, errors, spread


def synthetic():
    rows=[]
    for i in range(61):
        row=dict.fromkeys(STATE,0.)
        for w in WHEELS:
            row[w+'_travel_cm']=1
            row[w+'_wheel_m_s']=15
        row.update(time_s=i/20,gear=1,target_gear=1,yaw_rate_deg_s=-2,speed_m_s=15,
                   road_steer_deg=0,steer=i/100,brake=0,throttle=.2,handbrake=0)
        rows.append(row)
    return rows


def trajectory():
    return [dict(time=i/20,steer=(3-i)/10,road_steer_deg=2-i*.5,yaw_rate_deg_s=7-i,
                 body_slip_deg=-10+abs(i-5),x_m=i,y_m=0.,speed=16.) for i in range(12)]


class SlideTests(unittest.TestCase):
    def test_interpolation_and_hold(self):
        rows=synthetic()
        t,text=generate(rows,.5,2.5)
        self.assertEqual(t,.5)
        lines=text.splitlines()
        self.assertEqual(len(lines),242)
        self.assertEqual(len(lines[1].split(',')),22)
        self.assertAlmostEqual(float(lines[5].split(',')[2]),.105)
        _,held=generate(rows,.5,2.5,True)
        self.assertAlmostEqual(float(held.splitlines()[5].split(',')[2]),.10)

    def test_no_future_state_feedback(self):
        rows=synthetic()
        baseline=generate(rows,.5,2.5)
        for r in rows[12:]:
            r.update(x_m=700,yaw_deg=25,yaw_rate_deg_s=900,road_steer_deg=-12)
        self.assertEqual(generate(rows,.5,2.5),baseline)

    def test_invalid_sources(self):
        for field,v in [('time_s',8),('gear',0),('target_gear',2),('steer',-1.1),('brake',float('nan')),
                        ('handbrake',1),('x_m',float('inf'))]:
            rows=synthetic()
            rows[10][field]=v
            with self.assertRaises(ValueError):
                generate(rows,.5,2.5)
        with self.assertRaises(ValueError):
            generate(synthetic(),.5,4.)

    def test_event_timing_and_gates(self):
        a=trajectory()
        b=trajectory()
        ref=features(a)
        self.assertEqual(ref['peak_deg'],-10)
        self.assertAlmostEqual(ref['reversal_s'],.15)
        self.assertTrue(fidelity(ref,features(b),errors(list(zip(a,b)))))
        self.assertIsNone(spread([a,b])[1])
        self.assertTrue(spread([a,b,a])[1])
        b[1]['y_m']=.11
        self.assertFalse(spread([a,b,a])[1])
        b[2]['body_slip_deg']=None
        self.assertFalse(fidelity(ref,features(b),errors(list(zip(a,b)))))

    def test_brake_split_uses_recorded_clock(self):
        a,b=trajectory(),trajectory()
        for i,(x,y) in enumerate(zip(a,b)):
            x['brake']=.1 if i in (0,1,6) else float(i>=7)
            y['brake']=float(i>=4)
        b[5]['yaw_rate_deg_s']=-30
        b[6]['yaw_rate_deg_s']=-90
        result=entry_diagnostics(list(zip(a,b)))
        self.assertEqual(result['brake_s'],.30)
        self.assertEqual(result['max_pre_brake_yaw_error_pair'][0]['time'],.25)
        self.assertAlmostEqual(result['before_brake_rmse']['yaw_rate_deg_s'],32/(6**.5))
        self.assertAlmostEqual(result['from_brake_rmse']['yaw_rate_deg_s'],91/(6**.5))

    def test_stopped_is_not_recovered(self):
        rows=trajectory()
        for r in rows:
            r.update(body_slip_deg=1.,speed=0.)
        self.assertIsNone(recovery(rows,0)['moving_settled_s'])
        for r in rows:
            r.update(speed=10.)
        self.assertEqual(recovery(rows,0)['moving_settled_s'],0.)
        rows[4]['yaw_rate_deg_s']=30
        self.assertEqual(recovery(rows,0)['moving_settled_s'],.25)

    def test_regression_guard(self):
        a,b=trajectory(),trajectory()
        sets=[({'gear':1},a),({'gear':1},b)]
        with patch('regression.load',side_effect=sets):
            self.assertTrue(regression(Path('one'),Path('two')))
        b[0]['yaw_rate_deg_s']+=2
        with patch('regression.load',side_effect=sets):
            self.assertFalse(regression(Path('one'),Path('two')))
        sets[1]=({'gear':2},b)
        with patch('regression.load',side_effect=sets),self.assertRaises(ValueError):
            regression(Path('one'),Path('two'))

    def test_repeatable_does_not_mean_faithful(self):
        a,b=trajectory(),trajectory()
        for row in b:
            row['yaw_rate_deg_s']=1
        self.assertTrue(spread([b,b,b])[1])
        self.assertFalse(fidelity(features(a),features(b),errors(list(zip(a,b)))))


if __name__=='__main__':
    unittest.main()
