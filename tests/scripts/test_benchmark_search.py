#!/usr/bin/env python3

import importlib.util
import pathlib
import sys
import unittest


ROOT_DIR = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_PATH = ROOT_DIR / "scripts" / "benchmark_search.py"


def load_script_module():
    sys.path.insert(0, str(ROOT_DIR / "scripts"))
    spec = importlib.util.spec_from_file_location("benchmark_search", SCRIPT_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"unable to load script module from {SCRIPT_PATH}")

    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class BenchmarkSearchTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = load_script_module()

    def test_parameter_grid_for_complementary_filter_is_nonempty(self):
        grid = self.module.parameter_grid_for_algorithm("complementary_filter")
        self.assertTrue(grid)
        self.assertIn("acc_gain", grid[0])

    def test_overall_score_prefers_lower_errors(self):
        a = self.module.overall_score(
            {
                "quaternion": {"mean": 1.0, "p95": 2.0},
                "yaw_rmse_deg": 1.0,
                "static_drift_deg_per_s": 0.1,
                "roll_rmse_deg": 1.0,
                "pitch_rmse_deg": 1.0,
            }
        )
        b = self.module.overall_score(
            {
                "quaternion": {"mean": 2.0, "p95": 4.0},
                "yaw_rmse_deg": 2.0,
                "static_drift_deg_per_s": 0.2,
                "roll_rmse_deg": 2.0,
                "pitch_rmse_deg": 2.0,
            }
        )
        self.assertLess(a, b)

    def test_reduce_dataset_for_search_downsamples_independently(self):
        dataset = {
            "icm_rows": [1, 2, 3, 4],
            "reference_t_us": [10, 20, 30, 40],
            "reference_quat": [[1], [2], [3], [4]],
            "reference_euler_deg": [[11], [22], [33], [44]],
        }
        reduced = self.module.reduce_dataset_for_search(dataset, icm_step=2, ref_step=2)
        self.assertEqual(reduced["icm_rows"], [1, 3])
        self.assertEqual(reduced["reference_t_us"], [10, 30])
        self.assertEqual(reduced["reference_quat"], [[1], [3]])
        self.assertEqual(reduced["reference_euler_deg"], [[11], [33]])

    def test_parameter_grids_exist_for_additional_ahrs_candidates(self):
        for name in ("aqua", "ekf", "ukf"):
            with self.subTest(algorithm=name):
                grid = self.module.parameter_grid_for_algorithm(name)
                self.assertTrue(grid)


if __name__ == "__main__":
    unittest.main()
