#!/usr/bin/env python3

import importlib.util
import pathlib
import tempfile
import unittest


ROOT_DIR = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_PATH = ROOT_DIR / "scripts" / "guided_vqf_yaw_test.py"


def load_script_module():
    spec = importlib.util.spec_from_file_location("guided_vqf_yaw_test", SCRIPT_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"unable to load script module from {SCRIPT_PATH}")

    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class GuidedVqfYawTestTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = load_script_module()

    def test_classify_phase(self):
        self.assertEqual(self.module.classify_phase(0.0, 30.0, 5.0, 30.0), "settle_a")
        self.assertEqual(self.module.classify_phase(29.9, 30.0, 5.0, 30.0), "settle_a")
        self.assertEqual(self.module.classify_phase(30.1, 30.0, 5.0, 30.0), "move_to_new_angle")
        self.assertEqual(self.module.classify_phase(34.9, 30.0, 5.0, 30.0), "move_to_new_angle")
        self.assertEqual(self.module.classify_phase(35.1, 30.0, 5.0, 30.0), "settle_b")
        self.assertEqual(self.module.classify_phase(64.9, 30.0, 5.0, 30.0), "settle_b")

    def test_write_guided_csv_expands_values_into_columns(self):
        rows = [
            {
                "host_time_iso": "2026-04-05T01:00:00.000000+08:00",
                "host_time_us": 100,
                "values": [1.0, 2.0, 3.0],
            },
            {
                "host_time_iso": "2026-04-05T01:00:00.004000+08:00",
                "host_time_us": 4100,
                "values": [4.0, 5.0, 6.0],
            },
        ]
        phases = ["settle_a", "move_to_new_angle"]

        with tempfile.TemporaryDirectory() as temp_dir:
            output = pathlib.Path(temp_dir) / "guided.csv"
            self.module.write_guided_csv(output, rows, phases)
            lines = output.read_text(encoding="utf-8").strip().splitlines()

        self.assertEqual(lines[0], "host_time_iso,host_time_us,value0,value1,value2,phase")
        self.assertEqual(lines[1], "2026-04-05T01:00:00.000000+08:00,100,1.0,2.0,3.0,settle_a")
        self.assertEqual(lines[2], "2026-04-05T01:00:00.004000+08:00,4100,4.0,5.0,6.0,move_to_new_angle")


if __name__ == "__main__":
    unittest.main()
