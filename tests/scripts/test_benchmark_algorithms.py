#!/usr/bin/env python3

import importlib.util
import pathlib
import sys
import unittest


ROOT_DIR = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_PATH = ROOT_DIR / "scripts" / "benchmark_algorithms.py"


def load_script_module():
    sys.path.insert(0, str(ROOT_DIR / "scripts"))
    spec = importlib.util.spec_from_file_location("benchmark_algorithms", SCRIPT_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"unable to load script module from {SCRIPT_PATH}")

    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class BenchmarkAlgorithmsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = load_script_module()

    def test_algorithm_runner_returns_quaternion_per_reference_timestamp(self):
        dataset = {
            "icm_rows": [
                {"icm_t_us": 0, "icm_gyr": [0.0, 0.0, 0.0], "icm_acc": [0.0, 0.0, 9.80665]},
                {"icm_t_us": 2000, "icm_gyr": [0.0, 0.0, 0.0], "icm_acc": [0.0, 0.0, 9.80665]},
            ],
            "reference_t_us": [0, 2000],
        }
        result = self.module.replay_algorithm("integrator_bias", dataset, {})
        self.assertIn("quat", result)
        self.assertEqual(len(result["quat"]), 2)
        self.assertEqual(len(result["timestamps_us"]), 2)

    def test_apply_input_filters_preserves_length_and_timestamps(self):
        rows = [
            {"icm_t_us": 0, "icm_gyr": [0.0, 0.0, 1.0], "icm_acc": [0.0, 0.0, 9.8]},
            {"icm_t_us": 2000, "icm_gyr": [0.0, 0.0, 2.0], "icm_acc": [0.0, 0.0, 9.7]},
            {"icm_t_us": 4000, "icm_gyr": [0.0, 0.0, 3.0], "icm_acc": [0.0, 0.0, 9.6]},
        ]
        filtered = self.module.apply_input_filters(rows, {"acc_lpf_alpha": 0.5, "gyro_lpf_alpha": 0.5})
        self.assertEqual(len(filtered), 3)
        self.assertEqual([row["icm_t_us"] for row in filtered], [0, 2000, 4000])
        self.assertLess(filtered[1]["icm_gyr"][2], 2.0)
        self.assertGreater(filtered[1]["icm_gyr"][2], 1.0)

    def test_smooth_quaternion_series_keeps_unit_norm(self):
        quats = [
            [1.0, 0.0, 0.0, 0.0],
            [0.0, 1.0, 0.0, 0.0],
        ]
        smoothed = self.module.smooth_quaternion_series(quats, 0.5)
        self.assertEqual(len(smoothed), 2)
        for quat in smoothed:
            norm = sum(v*v for v in quat) ** 0.5
            self.assertAlmostEqual(norm, 1.0, places=6)

    def test_additional_ahrs_algorithms_replay_through_common_entrypoint(self):
        dataset = {
            "icm_rows": [
                {"icm_t_us": 0, "icm_gyr": [0.0, 0.0, 0.0], "icm_acc": [0.0, 0.0, 9.80665]},
                {"icm_t_us": 2000, "icm_gyr": [0.1, 0.0, 0.0], "icm_acc": [0.0, 0.0, 9.80665]},
                {"icm_t_us": 4000, "icm_gyr": [0.1, 0.0, 0.0], "icm_acc": [0.0, 0.0, 9.80665]},
            ],
            "reference_t_us": [0, 2000, 4000],
        }
        for name in ("aqua", "ekf", "ukf"):
            with self.subTest(algorithm=name):
                result = self.module.replay_algorithm(name, dataset, {})
                self.assertEqual(len(result["quat"]), 3)
                self.assertEqual(len(result["timestamps_us"]), 3)
                for quat in result["quat"]:
                    norm = sum(v*v for v in quat) ** 0.5
                    self.assertAlmostEqual(norm, 1.0, places=5)


if __name__ == "__main__":
    unittest.main()
