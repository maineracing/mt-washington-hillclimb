import unittest
from brake_pair import coast


class BrakePairTests(unittest.TestCase):
    def test_keep_tap_and_other_inputs(self):
        original = 'slide-v1-120hz\nseed\n.5,.1,0\n0,0,.5\n0,.03,-.4\n0,1,-1\n'
        edited,index = coast(original)
        self.assertEqual(index,2)
        self.assertEqual(edited,original.replace(',.03,',',0.0000000000,').replace(',1,',',0.0000000000,'))

    def test_reject_nonterminal_braking_or_throttle(self):
        for tail in ['0,.5,0','0,1,0\n0,0,0','.5,1,0']:
            with self.assertRaises(ValueError):
                coast('slide-v1-120hz\nseed\n0,0,0\n'+tail+'\n')


if __name__=='__main__':
    unittest.main()
