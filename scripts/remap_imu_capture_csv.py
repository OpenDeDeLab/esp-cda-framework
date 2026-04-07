#!/usr/bin/env python3

from __future__ import annotations

import argparse
import csv
import pathlib
import sys


OUTPUT_HEADERS = [
    "host_time_iso",
    "host_time_us",
    "icm_ax",
    "icm_ay",
    "icm_az",
    "im948_ax_aligned",
    "im948_ay_aligned",
    "im948_az_aligned",
]


def input_has_named_headers(fieldnames: list[str] | None) -> bool:
    if fieldnames is None:
        return False
    required = {"icm_ax", "icm_ay", "icm_az", "im948_ax", "im948_ay", "im948_az"}
    return required.issubset(set(fieldnames))


def remap_row(row: dict[str, str]) -> dict[str, float | str]:
    if "icm_ax" in row:
        icm_ax = float(row["icm_ax"])
        icm_ay = float(row["icm_ay"])
        icm_az = float(row["icm_az"])
        im948_ax = float(row["im948_ax"])
        im948_ay = float(row["im948_ay"])
        im948_az = float(row["im948_az"])
    else:
        icm_ax = float(row["value0"])
        icm_ay = float(row["value1"])
        icm_az = float(row["value2"])
        im948_ax = float(row["value3"])
        im948_ay = float(row["value4"])
        im948_az = float(row["value5"])

    return {
        "host_time_iso": row["host_time_iso"],
        "host_time_us": row["host_time_us"],
        "icm_ax": icm_ax,
        "icm_ay": icm_ay,
        "icm_az": icm_az,
        "im948_ax_aligned": -im948_ay,
        "im948_ay_aligned": im948_ax,
        "im948_az_aligned": im948_az,
    }


def default_output_path(input_path: pathlib.Path) -> pathlib.Path:
    return input_path.with_name(f"{input_path.stem}_aligned{input_path.suffix}")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Remap IM948 axes in a captured IMU CSV into the ICM frame.")
    parser.add_argument("input_csv", type=pathlib.Path, help="Input capture CSV path.")
    parser.add_argument("--output", type=pathlib.Path, help="Output CSV path. Defaults to <input>_aligned.csv")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    input_path = args.input_csv
    output_path = args.output or default_output_path(input_path)

    try:
        with input_path.open("r", encoding="utf-8", newline="") as input_handle:
            reader = csv.DictReader(input_handle)
            remapped_rows = [remap_row(row) for row in reader]

        output_path.parent.mkdir(parents=True, exist_ok=True)
        with output_path.open("w", encoding="utf-8", newline="") as output_handle:
            writer = csv.DictWriter(output_handle, fieldnames=OUTPUT_HEADERS)
            writer.writeheader()
            writer.writerows(remapped_rows)
    except Exception as exc:
        print(f"remap failed: {exc}", file=sys.stderr)
        return 1

    print(f"remapped {len(remapped_rows)} rows -> {output_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
