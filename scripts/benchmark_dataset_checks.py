#!/usr/bin/env python3

from __future__ import annotations

import argparse
import pathlib
import statistics
from typing import Any

from benchmark_metrics import load_benchmark_csv


def summarize_dataset(rows: list[dict[str, object]], expected_seconds: float | None = None) -> dict[str, Any]:
    if not rows:
        return {
            "row_count": 0,
            "capture_dt_us_mean": 0.0,
            "capture_dt_us_min": 0.0,
            "capture_dt_us_max": 0.0,
            "icm_hz_est": 0.0,
            "im948_unique_rows": 0,
            "im948_hz_est": 0.0,
            "final_overrun": 0,
            "usable": False,
            "notes": ["empty dataset"],
        }

    capture_times = [int(row["capture_t_us"]) for row in rows]
    dt_us = [capture_times[i] - capture_times[i - 1] for i in range(1, len(capture_times))]
    mean_dt = statistics.mean(dt_us) if dt_us else 0.0
    icm_hz_est = (1e6 / mean_dt) if mean_dt > 0 else 0.0

    im948_timestamps = [int(row["im948_t_us"]) for row in rows if "im948_t_us" in row]
    im948_unique_rows = 0
    last_im948_t_us = None
    for im948_t_us in im948_timestamps:
        if im948_t_us and im948_t_us != last_im948_t_us:
            im948_unique_rows += 1
            last_im948_t_us = im948_t_us

    if expected_seconds is not None and expected_seconds > 0:
        duration_s = expected_seconds
    elif len(capture_times) >= 2:
        duration_s = max((capture_times[-1] - capture_times[0]) / 1e6, 1e-6)
    else:
        duration_s = 0.0

    im948_hz_est = (im948_unique_rows / duration_s) if duration_s > 0 else 0.0
    final_overrun = int(rows[-1]["overrun"])

    notes: list[str] = []
    usable = True

    if abs(mean_dt - 2000.0) > 100.0:
        usable = False
        notes.append(f"capture_dt_us_mean out of range: {mean_dt:.3f}")
    if final_overrun != 0:
        usable = False
        notes.append(f"final_overrun is non-zero: {final_overrun}")
    if im948_hz_est < 200.0:
        usable = False
        notes.append(f"im948_hz_est below threshold: {im948_hz_est:.3f}")
    if not notes:
        notes.append("dataset passes first-pass quality gates")

    return {
        "row_count": len(rows),
        "capture_dt_us_mean": mean_dt,
        "capture_dt_us_min": min(dt_us) if dt_us else 0.0,
        "capture_dt_us_max": max(dt_us) if dt_us else 0.0,
        "icm_hz_est": icm_hz_est,
        "im948_unique_rows": im948_unique_rows,
        "im948_hz_est": im948_hz_est,
        "final_overrun": final_overrun,
        "usable": usable,
        "notes": notes,
    }


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Run first-pass benchmark dataset quality checks.")
    parser.add_argument("input_csv", type=pathlib.Path)
    parser.add_argument("--expected-seconds", type=float, default=None)
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    rows = load_benchmark_csv(args.input_csv)
    summary = summarize_dataset(rows, expected_seconds=args.expected_seconds)
    for key, value in summary.items():
        print(f"{key}: {value}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
