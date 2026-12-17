"""Synthetic checks for the two-factor lab. No session files required."""
import unittest
from sweep_build import overlay
from load_check import peak_load
from sweep_check import measure, infer, interaction, unboosted_grip, validate_effect
from sweep_run import CELLS, label
from run import WHEELS


class SweepTest(unittest.TestCase):
    def test_missing_measurements(self):
        rows=[dict(time=272+i/120, body_slip_deg=None) for i in range(300)]
        with self.assertRaisesRegex(ValueError, "No valid slip"):
            measure(rows, [], {}, False, False)
        solver={i:dict(FR_tire_load_N=str(i)) for i in range(30)}
        self.assertEqual(peak_load(solver,15),14.5)
        for edge in (0,29):
            with self.assertRaisesRegex(ValueError, "250 ms"):
                peak_load(solver,edge)

    def test_digressive_branches(self):
        for speed,slope,coeff in [(-.4,.26,3900),(.38,.12,4877),(-.1,.26,3900)]:
            v=speed if abs(speed)<=.12 else (1 if speed>0 else -1)*(.12+(abs(speed)-.12)*slope)
            row={'FL_trace_compression_cm':'11','FL_damper_m_s':str(speed),
                 'FL_pre_bar_N':str(5100+v*coeff)}
            self.assertAlmostEqual(infer(row,'FL'),coeff)
            row['FL_pre_bar_N']='0'
            self.assertIsNone(infer(row,'FL'))

    def test_no_bump_change(self):
        m=dict(compression=5000,rebound=4000,factor_n=7,factors=[1]*4)
        base=dict(compression=5000,rebound=5000)
        validate_effect(m,80,True,base)
        for change in [dict(compression=4800),dict(rebound=4600),dict(factor_n=3),dict(factors=[1.07]*4)]:
            with self.assertRaises(ValueError):
                validate_effect(dict(m,**change),80,True,base)

    def test_interaction_and_censoring(self):
        self.assertEqual(len(set(CELLS)),10)
        cells={label(r,o):dict(metrics={'m':r+20*o}) for r,o in CELLS}
        self.assertEqual(interaction(cells,80,'m'),0)
        cells['r80-off']['metrics']['m']=99
        self.assertEqual(interaction(cells,80,'m'),-1)
        cells['r100-off']['metrics']['m']=None
        self.assertIsNone(interaction(cells,80,'m'))

    def test_limit_verification(self):
        row={}
        for w in WHEELS:
            scale=1.68 if w.startswith('F') else 1.84
            for key,val in [('surface','gravel'),('road_grip',1),('material_mu',1),
                            ('tire_load_N',1000),('limit_N',1000*scale*1.45*1.1*.55**(-.1))]:
                row[w+'_'+key]=str(val)
        data={i:row for i in range(122,130)}
        self.assertEqual(unboosted_grip(data)[1],8)
        row['FL_limit_N']='800'
        with self.assertRaises(ValueError):
            unboosted_grip(data)

    def test_current_movement_source(self):
        from prepare import PUBLIC
        movement = (PUBLIC / 'unreal/CarSim/Source/CarSim/CarMovement.cpp').read_text(encoding='utf8')
        for late in (True, False):
            result = overlay(movement, late)
            self.assertIn('Effective*=ReboundFactor', result)
            self.assertEqual('bAtReversal && bOmitRallyGrip' in result, late)

    def test_overlay_fails_closed(self):
        with self.assertRaises(ValueError):
            overlay('new source',late=True)
