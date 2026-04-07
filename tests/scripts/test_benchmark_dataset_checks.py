#!/usr/bin/env python3

import importlib.util
import pathlib
import sys
import unittest


ROOT_DIR = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_PATH = ROOT_DIR / "scripts" / "benchmark_dataset_checks.py"


def load_script_module():
    sys.path.insert(0, str(ROOT_DIR / "scripts"))
    spec = importlib.util.spec_from_file_location("benchmark_dataset_checks", SCRIPT_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"unable to load script module from {SCRIPT_PATH}")

    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class BenchmarkDatasetChecksTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = load_script_module()

    def test_summarize_dataset_reports_expected_fields(self):
        rows = [
            {"capture_t_us": 0, "im948_t_us": 0, "overrun": 0},
            {"capture_t_us": 2000, "im948_t_us": 1000, "overrun": 0},
            {"capture_t_us": 4000, "im948_t_us": 2000, "overrun": 0},
        ]

        summary = self.module.summarize_dataset(rows, expected_seconds=0.004)

        self.assertIn("capture_dt_us_mean", summary)
        self.assertIn("im948_hz_est", summary)
        self.assertIn("usable", summary)
        self.assertEqual(summary["im948_unique_rows"], 2)
        self.assertTrue(summary["usable"])


if __name__ == "__main__":
    unittest.main()
