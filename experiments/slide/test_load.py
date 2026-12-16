"""Synthetic load and phase checks. No vehicle, game or user trace required."""
from copy import deepcopy
import unittest
from load_run import pulse
from load_check import bar_force, transfer, force_check, follow_roll, probe


class LoadTests(unittest.TestCase):
    def test_bar_clamp_and_conversion(self):
        self.assertAlmostEqual(bar_force(10,4,1100,1200,500),66)
        self.assertEqual(bar_force(10,4,1100,1200,20),20)
        self.assertEqual(bar_force(4,10,1100,10,500),-10)
        self.assertEqual(bar_force(4,10,0,10,500),0)

    def test_turn_sign_and_half_difference(self):
        self.assertEqual(transfer([5000,1000,3000,2000],1),(2000,500))
        self.assertEqual(transfer([1000,5000,2000,3000],-1),(2000,500))

    def test_contact_and_force_budget(self):
        x={}
        for w in ('FL','FR'):
            for k,v in dict(tire_load_N=500,fx_N=300,fy_N=400,limit_N=500,
                            contact=1,trace_hit=1,pre_bar_N=500,trace_compression_cm=5).items():
                x[w+'_'+k]=v
        self.assertEqual(force_check(x,1100),(0,0))
        self.assertEqual(force_check(dict(x,FR_limit_N=400),1100)[0],100)
        with self.assertRaises(ValueError):
            force_check(dict(x,FR_contact=0),1100)
        with self.assertRaises(ValueError):
            force_check(dict(x,FR_tire_load_N=-5),1100)
        self.assertEqual(force_check(dict(x,FR_trace_hit=0,FR_contact=0,FR_tire_load_N=0,
                                 FR_fx_N=0,FR_fy_N=0,FR_pre_bar_N=''),1100),(0,None))

    def test_force_direction(self):
        x=dict(roll_deg=0)
        for w in ('FL','FR','RL','RR'):
            x[w+'_fx_N']=100
            x[w+'_fy_N']=150
            x[w+'_steer_deg']=90
        self.assertAlmostEqual(follow_roll(x),400)

    def test_pulse(self):
        original='version\nseed\n'+'0,1,-0.8\n'*400
        for name,start in [('pulse-peak',264),('pulse-return',306)]:
            data=pulse(original,name).splitlines()[2:]
            self.assertEqual(len(data),400)
            self.assertEqual([i for i,x in enumerate(data) if x!='0,1,-0.8'],list(range(start,start+18)))
            self.assertTrue(all(x.startswith('0,1,') for x in data))
            self.assertAlmostEqual(float(data[start+3].split(',')[2]),-.7)
        with self.assertRaises(ValueError):
            pulse(original.replace('0,1,','0,0,'),'pulse-peak')

    def test_probe_uses_solver_step(self):
        d=dict(FL_surface='gravel',FR_surface='gravel',brake=1.,FL_clipped=1,
               FR_clipped=1,FR_tire_load_N=500,steer=-1,road_steer_deg=-20,
               yaw_rate_deg_s=10,body_slip_deg=-22)
        a={i:dict(d) for i in range(16)}
        b=deepcopy(a)
        b[2]['steer']=-.9
        b[14]['yaw_rate_deg_s']=12
        self.assertEqual(probe(a,b)['yaw'],2)
        b[1]['body_slip_deg']=1
        with self.assertRaises(ValueError):
            probe(a,b)


if __name__=='__main__':
    unittest.main()
