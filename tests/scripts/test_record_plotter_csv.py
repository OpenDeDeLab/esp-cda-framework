#!/usr/bin/env python3

import csv
import importlib.util
import pathlib
import tempfile
import unittest


ROOT_DIR = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_PATH = ROOT_DIR / "scripts" / "record_plotter_csv.py"


def load_script_module():
    spec = importlib.util.spec_from_file_location("record_plotter_csv", SCRIPT_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"unable to load script module from {SCRIPT_PATH}")

    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class RecordPlotterCsvTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = load_script_module()

    def test_parse_numeric_csv_line_accepts_valid_numeric_line(self):
        values = self.module.parse_numeric_csv_line("1.25,-2,3.500\n")
        self.assertEqual(values, [1.25, -2.0, 3.5])

    def test_parse_numeric_csv_line_rejects_non_numeric_line(self):
        self.assertIsNone(self.module.parse_numeric_csv_line("ICM42688 initialized\n"))
        self.assertIsNone(self.module.parse_numeric_csv_line(""))

    def test_csv_header_uses_sensor_axis_names_for_current_six_column_capture(self):
        self.assertEqual(
            self.module.csv_header(6),
            [
                "host_time_iso",
                "host_time_us",
                "icm_ax",
                "icm_ay",
                "icm_az",
                "im948_ax",
                "im948_ay",
                "im948_az",
            ],
        )

    def test_csv_header_uses_benchmark_names_for_current_14_column_capture(self):
        self.assertEqual(
            self.module.csv_header(14),
            [
                "host_time_iso",
                "host_time_us",
                "capture_t_us",
                "icm_t_us",
                "icm_gx",
                "icm_gy",
                "icm_gz",
                "icm_ax",
                "icm_ay",
                "icm_az",
                "im948_t_us",
                "im948_qw",
                "im948_qx",
                "im948_qy",
                "im948_qz",
                "overrun",
            ],
        )

    def test_csv_header_uses_full_vqf_names_for_current_22_column_capture(self):
        self.assertEqual(
            self.module.csv_header(22),
            [
                "host_time_iso",
                "host_time_us",
                "roll",
                "pitch",
                "yaw",
                "qw",
                "qx",
                "qy",
                "qz",
                "gx",
                "gy",
                "gz",
                "ax",
                "ay",
                "az",
                "anorm",
                "bx",
                "by",
                "bz",
                "dgz",
                "rest",
                "dt",
                "dur",
                "overrun",
            ],
        )

    def test_write_rows_creates_timestamped_csv_with_value_columns(self):
        rows = [
            {
                "host_time_iso": "2026-04-04T21:00:00.123456+08:00",
                "host_time_us": 123456,
                "values": [9.81, 9.74],
            },
            {
                "host_time_iso": "2026-04-04T21:00:00.127456+08:00",
                "host_time_us": 127456,
                "values": [9.80, 9.73],
            },
        ]

        with tempfile.TemporaryDirectory() as temp_dir:
            output_path = pathlib.Path(temp_dir) / "capture.csv"
            self.module.write_rows_to_csv(output_path, rows, column_count=2)

            with output_path.open("r", encoding="utf-8", newline="") as handle:
                reader = csv.reader(handle)
                csv_rows = list(reader)

        self.assertEqual(csv_rows[0], ["host_time_iso", "host_time_us", "value0", "value1"])
        self.assertEqual(csv_rows[1], ["2026-04-04T21:00:00.123456+08:00", "123456", "9.81", "9.74"])
        self.assertEqual(csv_rows[2], ["2026-04-04T21:00:00.127456+08:00", "127456", "9.8", "9.73"])


if __name__ == "__main__":
    unittest.main()
