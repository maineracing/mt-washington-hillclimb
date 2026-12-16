"""Offline invariants for the driving-suite runner. No Unreal installation required."""
from collections import Counter
import unittest
from unittest.mock import patch

import driving_suite as suite


class DrivingSuiteTests(unittest.TestCase):
    def test_matrix(self):
        jobs = list(suite.matrix())
        self.assertEqual(len(jobs), 144)
        self.assertEqual(len({suite.label(*j) for j in jobs}), len(jobs))
        self.assertEqual({j[0] for j in jobs}, {"circle", "slalom", "trail", "lift", "split",
                                                "crest", "exit", "gravel"})
        counts = Counter((case, side, control, speed) for case, side, _, control, speed in jobs)
        for case, side, control, speed in counts:
            for direction in ("left", "right"):
                self.assertEqual(counts[case, direction, control, speed], 3)
                if case in suite.PAIRED:
                    self.assertEqual(counts[case, direction, 1-control, speed], 3)

    def test_missing_solver_step_and_marker(self):
        driver = [dict(dt_s="0", physics_step="")]
        physics = []
        for step in range(1, 181):
            driver.append(dict(dt_s="0.008333", physics_step=str(step), marker="0", profile="midnight26",
                               ffb_source="virtual", ffb_motor_request="", recoveries="0"))
            physics.append(dict(time_s=str((step-1)/120), step=str(step), marker="0"))
        setup = dict(active_car="670 HP", peak_torque_nm=922, nominal_rear_share=.55,
                     setup=dict(parameters=dict(mass_kg=1120), tire_type="Racing",
                                driver_aids=dict(traction_control="Auto", abs="High")))
        check = lambda: suite.check_trace(driver, physics, setup, "slalom", False)
        self.assertEqual(len(check()), 180)
        physics[22]["marker"] = "1"
        with self.assertRaisesRegex(ValueError, "markers"):
            check()
        driver[23]["marker"] = "1"
        driver[23]["dt_s"] = "0.016667"
        with self.assertRaisesRegex(ValueError, "Driver gap"):
            check()
        del physics[33]
        with self.assertRaisesRegex(ValueError, "Solver gap"):
            check()

    def test_solver_rate_and_drops(self):
        for dt, dropped in [(1/60, 0), (1/120, 1)]:
            with patch("cornering.read_csv", return_value=[dict(dt_s=dt, dropped=dropped)]):
                with self.assertRaises(ValueError):
                    list(suite.checked_steps("trace"))

    def test_entry_comparison_excludes_first_changed_input(self):
        rows = [dict(speed="12", marker="0") for _ in range(200)]
        rows[150]["marker"] = "2"
        before = suite.entry_signature("lift", rows)
        rows[150]["speed"] = "10"
        self.assertEqual(before, suite.entry_signature("lift", rows))
        rows[149]["speed"] = "10"
        self.assertNotEqual(before, suite.entry_signature("lift", rows))

    def test_touchdown_needs_continuous_recovery(self):
        def frame(air, pitch_rate):
            r = dict(marker="0", speed_m_s="26", steer="0", throttle="0", y_m="0",
                     yaw_deg="0", yaw_rate_deg_s="0", pitch_deg="0", vertical_g="0",
                     pitch_rate_deg_s=str(pitch_rate))
            for w in suite.WHEELS:
                r[w+"_contact"] = r[w+"_trace_hit"] = "0" if air else "1"
                r[w+"_tire_load_N"] = "0" if air else "2800"
            return r
        rows = [frame(False, 0), frame(True, 0)] + [frame(False, 0)]*5 + [frame(True, 0)]*60
        rows[0]["marker"] = "1"
        rows += [frame(False, 0)]*29 + [frame(False, 7)] + [frame(False, 0)]*60
        result = suite.landing(rows)
        self.assertEqual(result["air_s"], .5)
        self.assertEqual(result["settle_s"], .25)
        self.assertEqual(result["peak_load_N"], 11200)
        # Dwell and flight are physical times even in the finer step study.
        for ratio in (2, 4):
            repeated = [r for r in rows for _ in range(ratio)]
            fine = suite.landing(repeated, 120*ratio)
            self.assertEqual(fine["air_s"], .5)
            self.assertEqual(fine["settle_s"], .25)


if __name__ == "__main__":
    unittest.main()
