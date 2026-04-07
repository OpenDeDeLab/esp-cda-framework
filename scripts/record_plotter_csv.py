#!/usr/bin/env python3

from __future__ import annotations

import argparse
import csv
import datetime as dt
import pathlib
import sys
import time
from typing import Iterable

try:
    import serial  # type: ignore
except ImportError:  # pragma: no cover - exercised in real runtime only
    serial = None


DEFAULT_PORT = "/dev/cu.usbmodem1301"
DEFAULT_BAUD = 921600
DEFAULT_DURATION_SECONDS = 10.0
DEFAULT_OUTPUT_DIR = "captures"
CURRENT_SIX_COLUMN_NAMES = [
    "icm_ax",
    "icm_ay",
    "icm_az",
    "im948_ax",
    "im948_ay",
    "im948_az",
]
CURRENT_BENCHMARK_14_COLUMN_NAMES = [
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
]
CURRENT_VQF_FULL_COLUMN_NAMES = [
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
]


def parse_numeric_csv_line(line: str) -> list[float] | None:
    stripped = line.strip()
    if not stripped:
        return None

    parts = stripped.split(",")
    values: list[float] = []
    try:
        for part in parts:
            values.append(float(part))
    except ValueError:
        return None

    return values if values else None


def csv_header(column_count: int) -> list[str]:
    if column_count == len(CURRENT_SIX_COLUMN_NAMES):
        data_columns = CURRENT_SIX_COLUMN_NAMES
    elif column_count == len(CURRENT_BENCHMARK_14_COLUMN_NAMES):
        data_columns = CURRENT_BENCHMARK_14_COLUMN_NAMES
    elif column_count == len(CURRENT_VQF_FULL_COLUMN_NAMES):
        data_columns = CURRENT_VQF_FULL_COLUMN_NAMES
    else:
        data_columns = [f"value{i}" for i in range(column_count)]

    return ["host_time_iso", "host_time_us", *data_columns]


def write_rows_to_csv(
    output_path: pathlib.Path, rows: Iterable[dict[str, object]], column_count: int
) -> None:
    output_path.parent.mkdir(parents=True, exist_ok=True)

    with output_path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(csv_header(column_count))
        for row in rows:
            writer.writerow(
                [
                    row["host_time_iso"],
                    row["host_time_us"],
                    *row["values"],
                ]
            )


def default_output_path(output_dir: pathlib.Path) -> pathlib.Path:
    now = dt.datetime.now().astimezone()
    stamp = now.strftime("%Y%m%d_%H%M%S")
    return output_dir / f"serial_capture_{stamp}.csv"


def capture_rows(port: str, baud: int, duration_seconds: float) -> tuple[list[dict[str, object]], int]:
    if serial is None:
        raise RuntimeError(
            "pyserial is required. Run with ./scripts/with-idf.sh python or install pyserial."
        )

    rows: list[dict[str, object]] = []
    column_count: int | None = None
    deadline = time.monotonic() + duration_seconds

    with serial.Serial(port, baudrate=baud, timeout=0.2) as ser:  # type: ignore[attr-defined]
        ser.reset_input_buffer()

        while time.monotonic() < deadline:
            raw_line = ser.readline()
            if not raw_line:
                continue

            line = raw_line.decode("utf-8", errors="replace")
            values = parse_numeric_csv_line(line)
            if values is None:
                continue

            if column_count is None:
                column_count = len(values)
            elif len(values) != column_count:
                continue

            now = dt.datetime.now().astimezone()
            rows.append(
                {
                    "host_time_iso": now.isoformat(timespec="microseconds"),
                    "host_time_us": time.time_ns() // 1000,
                    "values": values,
                }
            )

    if column_count is None:
        raise RuntimeError("No numeric CSV data was captured from the serial port.")

    return rows, column_count


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Record numeric serial plotter data to CSV.")
    parser.add_argument("--port", default=DEFAULT_PORT, help=f"Serial port (default: {DEFAULT_PORT})")
    parser.add_argument("--baud", type=int, default=DEFAULT_BAUD, help=f"Baud rate (default: {DEFAULT_BAUD})")
    parser.add_argument(
        "--seconds",
        type=float,
        default=DEFAULT_DURATION_SECONDS,
        help=f"Capture duration in seconds (default: {DEFAULT_DURATION_SECONDS})",
    )
    parser.add_argument(
        "--output",
        type=pathlib.Path,
        help="Full output CSV path. If omitted, writes into captures/ with a timestamped filename.",
    )
    parser.add_argument(
        "--output-dir",
        type=pathlib.Path,
        default=pathlib.Path(DEFAULT_OUTPUT_DIR),
        help=f"Output directory for auto-named captures (default: {DEFAULT_OUTPUT_DIR})",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    output_path = args.output or default_output_path(args.output_dir)

    try:
        rows, column_count = capture_rows(args.port, args.baud, args.seconds)
        write_rows_to_csv(output_path, rows, column_count)
    except Exception as exc:
        print(f"capture failed: {exc}", file=sys.stderr)
        return 1

    print(f"captured {len(rows)} rows -> {output_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
