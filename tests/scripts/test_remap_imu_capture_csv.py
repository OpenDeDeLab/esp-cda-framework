#!/usr/bin/env python3

import importlib.util
import pathlib
import unittest


ROOT_DIR = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_PATH = ROOT_DIR / "scripts" / "remap_imu_capture_csv.py"


def load_script_module():
    spec = importlib.util.spec_from_file_location("remap_imu_capture_csv", SCRIPT_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"unable to load script module from {SCRIPT_PATH}")

    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class RemapImuCaptureCsvTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = load_script_module()

    def test_remap_row_supports_old_value_headers(self):
        input_row = {
            "host_time_iso": "2026-04-04T22:41:23.172392+08:00",
            "host_time_us": "1775313683172400",
            "value0": "-8.296",
            "value1": "-3.633",
            "value2": "18.2",
            "value3": "-3.015",
            "value4": "8.317",
            "value5": "16.997",
        }

        remapped = self.module.remap_row(input_row)

        self.assertEqual(remapped["icm_ax"], -8.296)
        self.assertEqual(remapped["icm_ay"], -3.633)
        self.assertEqual(remapped["icm_az"], 18.2)
        self.assertEqual(remapped["im948_ax_aligned"], -8.317)
        self.assertEqual(remapped["im948_ay_aligned"], -3.015)
        self.assertEqual(remapped["im948_az_aligned"], 16.997)

    def test_remap_row_supports_named_headers(self):
        input_row = {
            "host_time_iso": "2026-04-04T22:41:23.172392+08:00",
            "host_time_us": "1775313683172400",
            "icm_ax": "-8.296",
            "icm_ay": "-3.633",
            "icm_az": "18.2",
            "im948_ax": "-3.015",
            "im948_ay": "8.317",
            "im948_az": "16.997",
        }

        remapped = self.module.remap_row(input_row)

        self.assertEqual(remapped["im948_ax_aligned"], -8.317)
        self.assertEqual(remapped["im948_ay_aligned"], -3.015)
        self.assertEqual(remapped["im948_az_aligned"], 16.997)


if __name__ == "__main__":
    unittest.main()
