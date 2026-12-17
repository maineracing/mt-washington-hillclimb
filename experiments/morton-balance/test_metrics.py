"""Synthetic Morton measurements on a constant-speed straight."""
import unittest

from drive import script
from metrics import calc


class MetricsTest(unittest.TestCase):
    def setUp(self):
        self.rows = []
        for i in range(82):
            row = dict(time_s=i/20, speed_m_s=10, route_m=1110+i/2,
                       hill_offset_m=0, yaw_rate_deg_s=0, roll_deg=0,
                       body_slip_deg=0, throttle=0.5, brake=0, steer=0,
                       RL_tire_load_N=2500, RR_tire_load_N=2500,
                       RL_contact="1", RR_contact="1")
            row.update({wheel+"_surface": "gravel" for wheel in ("FL","FR","RL","RR")})
            self.rows.append(row)

    def test_duration_and_recovery(self):
        for row in self.rows[44:48]:
            row.update(RR_contact="0", RR_tire_load_N=0, RR_surface="soil", body_slip_deg=-12)
        result = calc(self.rows, 0)
        for key in ("air", "light", "zero", "outside", "settled"):
            self.assertEqual(result[key], 0.2, key)
        self.assertEqual(result["gate"], 36)
        self.assertEqual(result["distance"], 1150)
        self.assertEqual(result["slip"], 12)

    def test_pedal_window(self):
        original = script(self.rows).splitlines()
        reduced = script(self.rows, pedal=0.5).splitlines()
        self.assertEqual(len(original), 188)
        self.assertEqual(original[:2], reduced[:2])
        self.assertEqual(float(reduced[2].split(",")[0]), 0.25)
        self.assertEqual(original[21:], reduced[21:])


if __name__ == "__main__":
    unittest.main()
