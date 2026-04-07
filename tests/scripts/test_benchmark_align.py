#!/usr/bin/env python3

import importlib.util
import pathlib
import sys
import unittest


ROOT_DIR = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_PATH = ROOT_DIR / "scripts" / "benchmark_align.py"


def load_script_module():
    sys.path.insert(0, str(ROOT_DIR / "scripts"))
    spec = importlib.util.spec_from_file_location("benchmark_align", SCRIPT_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"unable to load script module from {SCRIPT_PATH}")

    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class BenchmarkAlignTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = load_script_module()

    def test_make_quaternion_sign_continuous_flips_only_when_needed(self):
        quats = [[1, 0, 0, 0], [-1, 0, 0, 0]]
        fixed = self.module.make_quaternion_sign_continuous(quats)
        self.assertEqual(fixed[0], [1.0, 0.0, 0.0, 0.0])
        self.assertEqual(fixed[1], [1.0, -0.0, -0.0, -0.0])

    def test_apply_fixed_time_shift_moves_algorithm_timestamps(self):
        shifted = self.module.apply_fixed_time_shift_us([0, 2000, 4000], 1000)
        self.assertEqual(shifted, [1000, 3000, 5000])

    def test_estimate_segment_yaw_offset_uses_first_sample_only(self):
        ref = [[0.0, 0.0, 10.0], [0.0, 0.0, 20.0]]
        cand = [[0.0, 0.0, 15.0], [0.0, 0.0, 30.0]]
        offset = self.module.estimate_segment_yaw_offset_deg(ref, cand)
        self.assertEqual(offset, 5.0)


if __name__ == "__main__":
    unittest.main()
