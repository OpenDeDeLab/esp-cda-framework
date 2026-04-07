#!/usr/bin/env python3

import importlib.util
import pathlib
import sys
import unittest


ROOT_DIR = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_PATH = ROOT_DIR / "scripts" / "benchmark_replay.py"


def load_script_module():
    sys.path.insert(0, str(ROOT_DIR / "scripts"))
    spec = importlib.util.spec_from_file_location("benchmark_replay", SCRIPT_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"unable to load script module from {SCRIPT_PATH}")

    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class BenchmarkReplayTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = load_script_module()

    def test_evaluate_algorithm_with_series_returns_aligned_series(self):
        dataset = {
            "icm_rows": [
                {"icm_t_us": 0, "icm_gyr": [0.0, 0.0, 0.0], "icm_acc": [0.0, 0.0, 9.80665]},
                {"icm_t_us": 2000, "icm_gyr": [0.0, 0.0, 0.0], "icm_acc": [0.0, 0.0, 9.80665]},
            ],
            "reference_t_us": [0, 2000],
            "reference_quat": [[1.0, 0.0, 0.0, 0.0], [1.0, 0.0, 0.0, 0.0]],
            "reference_euler_deg": [[0.0, 0.0, 0.0], [0.0, 0.0, 0.0]],
        }
        result = self.module.evaluate_algorithm_with_series(dataset, "integrator_bias", {})
        self.assertEqual(len(result["aligned_quat"]), 2)
        self.assertEqual(len(result["aligned_euler_deg"]), 2)
        self.assertEqual(len(result["reference_euler_deg"]), 2)

    def test_build_dataset_supports_guide_v1_preprocess(self):
        rows = [
            {
                "host_time_us": 100,
                "capture_t_us": 1000,
                "icm_t_us": 900,
                "icm_gyr": [1.0, 2.0, 3.0],
                "icm_acc": [4.0, 5.0, 6.0],
                "im948_t_us": 800,
                "im948_quat": [1.0, 0.0, 0.0, 0.0],
                "overrun": 0,
            },
            {
                "host_time_us": 2100,
                "capture_t_us": 3000,
                "icm_t_us": 2900,
                "icm_gyr": [1.0, 2.0, 3.0],
                "icm_acc": [4.0, 5.0, 6.0],
                "im948_t_us": 2800,
                "im948_quat": [1.0, 0.0, 0.0, 0.0],
                "overrun": 0,
            },
        ]
        dataset = self.module.build_dataset(rows, preprocess_mode="guide_v1", static_bias_seconds=1.0)
        self.assertIn("icm_gyro_bias_dps", dataset)
        self.assertEqual(dataset["icm_gyro_bias_dps"], [2.0, -1.0, 3.0])
        self.assertEqual(dataset["icm_rows"][0]["icm_acc"], [5.0, -4.0, 6.0])
        self.assertEqual(dataset["icm_rows"][0]["icm_gyr"], [0.0, 0.0, 0.0])


if __name__ == "__main__":
    unittest.main()
