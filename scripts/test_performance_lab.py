"""Synthetic checks for the Performance Lab report and comparison rules."""
import copy
import json
import struct
import math
from pathlib import Path
import tempfile
import unittest

import performance_lab as lab


def frame(ms):
    return dict(frame_ms=ms, game_ms=4, render_ms=3, gpu_ms=6, vehicle_ms=.25, telemetry_ms=0)


class PerformanceTests(unittest.TestCase):
    def test_wall_clock_and_tail(self):
        samples = [frame(10) for _ in range(198)] + [frame(40), frame(60)]
        samples[-1]["telemetry_ms"] = 51
        values = lab.metrics(samples)
        self.assertEqual(values["log_max_ms"], 51)
        self.assertEqual(values["log_spikes"], 1)
        self.assertAlmostEqual(values["fps"], 200000 / 2080)
        self.assertEqual(values["low"], 20)
        self.assertEqual(values["p99_ms"], 10)
        self.assertEqual(values["spikes"], 2)
        self.assertEqual(values["max_ms"], 60)

    def test_unavailable_timers_and_pause(self):
        samples = [frame(10) for _ in range(100)]
        samples[0].update(vehicle_ms=0, gpu_ms=0)
        values = lab.metrics(samples)
        self.assertIsNone(values["gpu_ms"])
        self.assertAlmostEqual(values["vehicle_ms"], .2475)
        for bad in (math.nan, -1, math.inf, 0):
            samples[0]["frame_ms"] = bad
            with self.assertRaises(ValueError):
                lab.metrics(samples)
        with self.assertRaises(ValueError):
            lab.metrics([])

    def test_render_probe(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            saved = root / "diagnostics/Saved"
            (saved / "Tests").mkdir(parents=True)
            info = dict(width=1280, height=720, route="nefr-2021-morton-cutoff/forward")
            for tick in (120, 600, 1200, 1800):
                name = f"view-{tick:04d}"
                info[name] = tick / 10
                image = saved / (name + ".png")
                image.write_bytes(b"\x89PNG\r\n\x1a\n" + struct.pack(">I4sII", 13, b"IHDR", 1280, 720))
            (saved / "Tests/performance.json").write_text(json.dumps(info))
            csv = saved / "passes.csv"
            header = "EVENTS,GPU/Basepass"
            final = header + ",GPU/Shadows"
            csv.write_text(header + "\n" + ",1\n" * 120 + ",3,6\n" * 120 + final + "\n")
            data = lab.diagnostics(root, (1280, 720))
            self.assertEqual(data["passes"], {"Basepass": 2, "Shadows": 3})
            html = lab.render_diagnostics(dict(diagnostics=data, prior_diagnostics=data, prior_path="../before"))
            self.assertIn("../before/diagnostics/Saved/view-1800.png", html)
            with self.assertRaises(ValueError):
                lab.diagnostics(root, (1920, 1080))
            csv.write_text(header + "\n,1\n" + header)
            with self.assertRaises(ValueError):
                lab.diagnostics(root, (1280, 720))
            image.unlink()
            with self.assertRaisesRegex(ValueError, "Missing screenshot"):
                lab.diagnostics(root, (1280, 720))

    def test_recording_drain(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            logs = folder / "Saved/Logs"
            files = folder / "Saved/Telemetry"
            logs.mkdir(parents=True)
            files.mkdir()
            log = logs / "CarSim.log"
            line = "Recording drained: writes=2 game_thread=0 driver=4 physics=0 setup=2"
            log.write_text(line)
            (files / "test.csv").write_bytes(b"abc\n")
            setup = files / "test.csv.setups.jsonl"
            setup.write_bytes(b"{}")
            self.assertEqual(lab.check_recording(folder), 2)
            log.write_text(line.replace("game_thread=0", "game_thread=1"))
            with self.assertRaises(ValueError):
                lab.check_recording(folder)
            log.write_text(line)
            setup.write_bytes(b"")
            with self.assertRaises(ValueError):
                lab.check_recording(folder)

    def test_report(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "garage-1"
            data = root / "Saved/Tests"
            data.mkdir(parents=True)
            (root / "result.json").write_text('{"test":"perf_garage","passed":true}')
            info = dict(cpu="<cpu>", gpu="GPU", rhi="D3D12", width=1280, height=720, engine="UE",
                        setup={}, route="", wear=True, trees=0, hism_instances=9, vram_mib=512, warmup=60, step_s=1/60, frames=100,
                        startup_s=4, entry_ms=25, peak_mib=2000)
            (data / "performance.json").write_text(json.dumps(info))
            csv = data / "frames.csv"
            csv.write_text("frame_ms,game_ms,render_ms,gpu_ms,vehicle_ms,telemetry_ms,gc_ms,draw_calls,primitives\n" + "10,4,3,6,0.25,0,0,120,40000\n" * 100)
            trial = lab.capture(root, "garage", 300, "content")
            self.assertEqual(trial["metrics"]["draw_calls"], 120)
            self.assertEqual(trial["metrics"]["primitives"], 40000)
            self.assertEqual(trial["metrics"]["vram_mib"], 512)
            with self.assertRaises(ValueError):
                lab.capture(root, "garage", 300, "content", (1920, 1080))
            csv.write_text(csv.read_text() + "10,4,3,6,0.25,0,0,120,40000\n")
            with self.assertRaises(ValueError):
                lab.capture(root, "garage", 300, "content")
            batch = dict(protocol=lab.PROTOCOL, revision="abc", dirty=True, cases={"garage": [trial]})
            reference = copy.deepcopy(batch)
            outlier = copy.deepcopy(trial)
            outlier["metrics"]["mean_ms"] = 100
            batch["cases"]["garage"].extend([outlier, trial])
            self.assertFalse(lab.compare(batch, reference, 5)[1])
            trial["metrics"]["mean_ms"] = 12
            batch["changes"], errors = lab.compare(batch, reference, 5)
            self.assertEqual(len(errors), 1)
            html = lab.render(batch)
            self.assertIn("&lt;cpu&gt;", html)
            self.assertIn("+20.0%", html)
            self.assertIn("Frames 100–100 · 10.00 ms", html)
            self.assertIn("garage-1/Saved/Tests/frames.csv", html)
            reference["cases"]["garage"][0]["settings"]["assets"] = "different"
            with self.assertRaises(ValueError):
                lab.compare(batch, reference, 5)


if __name__ == "__main__":
    unittest.main()
