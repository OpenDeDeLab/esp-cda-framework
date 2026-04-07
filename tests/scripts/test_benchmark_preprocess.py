#!/usr/bin/env python3

import importlib.util
import pathlib
import sys
import unittest


ROOT_DIR = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_PATH = ROOT_DIR / "scripts" / "benchmark_preprocess.py"


def load_script_module():
    sys.path.insert(0, str(ROOT_DIR / "scripts"))
    spec = importlib.util.spec_from_file_location("benchmark_preprocess", SCRIPT_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"unable to load script module from {SCRIPT_PATH}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class BenchmarkPreprocessTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = load_script_module()

    def test_align_icm_axes_to_im948_applies_expected_xy_rotation(self):
        rows = [
            {
                "icm_t_us": 0,
                "icm_gyr": [1.0, 2.0, 3.0],
                "icm_acc": [4.0, 5.0, 6.0],
            }
        ]
        aligned = self.module.align_icm_axes_to_im948(rows)
        self.assertEqual(aligned[0]["icm_gyr"], [2.0, -1.0, 3.0])
        self.assertEqual(aligned[0]["icm_acc"], [5.0, -4.0, 6.0])

    def test_preprocess_icm_rows_guide_v1_estimates_and_removes_static_bias(self):
        rows = [
            {"icm_t_us": 0, "icm_gyr": [1.0, 10.0, 100.0], "icm_acc": [0.0, 0.0, 9.8]},
            {"icm_t_us": 500_000, "icm_gyr": [1.0, 10.0, 100.0], "icm_acc": [0.0, 0.0, 9.8]},
            {"icm_t_us": 1_500_000, "icm_gyr": [2.0, 20.0, 200.0], "icm_acc": [0.0, 0.0, 9.8]},
        ]
        corrected, bias = self.module.preprocess_icm_rows_guide_v1(rows, static_seconds=1.0)
        self.assertEqual(bias, [10.0, -1.0, 100.0])
        self.assertEqual(corrected[0]["icm_gyr"], [0.0, 0.0, 0.0])
        self.assertEqual(corrected[2]["icm_gyr"], [10.0, -1.0, 100.0])


if __name__ == "__main__":
    unittest.main()
