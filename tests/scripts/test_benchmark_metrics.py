#!/usr/bin/env python3

import importlib.util
import pathlib
import tempfile
import unittest


ROOT_DIR = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_PATH = ROOT_DIR / "scripts" / "benchmark_metrics.py"


def load_script_module():
    spec = importlib.util.spec_from_file_location("benchmark_metrics", SCRIPT_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"unable to load script module from {SCRIPT_PATH}")

    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class BenchmarkMetricsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = load_script_module()

    def test_split_streams_deduplicates_im948_by_timestamp(self):
        rows = [
            {
                "host_time_iso": "2026-04-05T10:00:00.000000+08:00",
                "host_time_us": "100",
                "capture_t_us": "1000",
                "icm_t_us": "900",
                "icm_gx": "1",
                "icm_gy": "2",
                "icm_gz": "3",
                "icm_ax": "4",
                "icm_ay": "5",
                "icm_az": "6",
                "im948_t_us": "800",
                "im948_qw": "1",
                "im948_qx": "0",
                "im948_qy": "0",
                "im948_qz": "0",
                "overrun": "0",
            },
            {
                "host_time_iso": "2026-04-05T10:00:00.002000+08:00",
                "host_time_us": "2100",
                "capture_t_us": "3000",
                "icm_t_us": "2900",
                "icm_gx": "1.1",
                "icm_gy": "2.1",
                "icm_gz": "3.1",
                "icm_ax": "4.1",
                "icm_ay": "5.1",
                "icm_az": "6.1",
                "im948_t_us": "800",
                "im948_qw": "1",
                "im948_qx": "0",
                "im948_qy": "0",
                "im948_qz": "0",
                "overrun": "0",
            },
            {
                "host_time_iso": "2026-04-05T10:00:00.004000+08:00",
                "host_time_us": "4100",
                "capture_t_us": "5000",
                "icm_t_us": "4900",
                "icm_gx": "1.2",
                "icm_gy": "2.2",
                "icm_gz": "3.2",
                "icm_ax": "4.2",
                "icm_ay": "5.2",
                "icm_az": "6.2",
                "im948_t_us": "4000",
                "im948_qw": "0",
                "im948_qx": "1",
                "im948_qy": "0",
                "im948_qz": "0",
                "overrun": "0",
            },
        ]

        icm_rows, im_rows = self.module.split_streams(rows)

        self.assertEqual(len(icm_rows), 3)
        self.assertEqual(len(im_rows), 2)
        self.assertEqual(im_rows[0]["im948_t_us"], 800)
        self.assertEqual(im_rows[1]["im948_t_us"], 4000)

    def test_make_quaternion_sign_continuous_flips_negative_neighbor(self):
        quats = [
            [1.0, 0.0, 0.0, 0.0],
            [-1.0, 0.0, 0.0, 0.0],
            [0.0, 1.0, 0.0, 0.0],
        ]

        fixed = self.module.make_quaternion_sign_continuous(quats)

        self.assertEqual(fixed[0], [1.0, 0.0, 0.0, 0.0])
        self.assertEqual(fixed[1], [1.0, -0.0, -0.0, -0.0])
        self.assertEqual(fixed[2], [0.0, 1.0, 0.0, 0.0])

    def test_quaternion_angle_error_deg_is_zero_for_same_orientation(self):
        err = self.module.quaternion_angle_error_deg([1.0, 0.0, 0.0, 0.0], [1.0, 0.0, 0.0, 0.0])
        self.assertAlmostEqual(err, 0.0, places=6)


if __name__ == "__main__":
    unittest.main()
