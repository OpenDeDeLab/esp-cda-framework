#!/usr/bin/env python3

from __future__ import annotations

import csv
import math
import pathlib
import statistics
from typing import Iterable


def load_benchmark_csv(path: pathlib.Path) -> list[dict[str, object]]:
    rows = []
    with path.open("r", encoding="utf-8", newline="") as handle:
        for row in csv.DictReader(handle):
            rows.append(
                {
                    "host_time_us": int(float(row["host_time_us"])),
                    "capture_t_us": int(float(row["capture_t_us"])),
                    "icm_t_us": int(float(row["icm_t_us"])),
                    "icm_gyr": [float(row["icm_gx"]), float(row["icm_gy"]), float(row["icm_gz"])],
                    "icm_acc": [float(row["icm_ax"]), float(row["icm_ay"]), float(row["icm_az"])],
                    "im948_t_us": int(float(row["im948_t_us"])),
                    "im948_quat": [float(row["im948_qw"]), float(row["im948_qx"]), float(row["im948_qy"]), float(row["im948_qz"])],
                    "overrun": int(float(row["overrun"])),
                }
            )
    return rows


def split_streams(rows: list[dict[str, object]]) -> tuple[list[dict[str, object]], list[dict[str, object]]]:
    icm_rows = []
    im_rows = []
    last_im948_t_us = None

    for row in rows:
        if "icm_gyr" in row:
            icm_row = {
                "capture_t_us": row["capture_t_us"],
                "icm_t_us": row["icm_t_us"],
                "icm_gyr": row["icm_gyr"],
                "icm_acc": row["icm_acc"],
                "overrun": row["overrun"],
            }
            im948_t_us = row["im948_t_us"]
            im948_quat = row["im948_quat"]
        else:
            icm_row = {
                "capture_t_us": int(float(row["capture_t_us"])),
                "icm_t_us": int(float(row["icm_t_us"])),
                "icm_gyr": [float(row["icm_gx"]), float(row["icm_gy"]), float(row["icm_gz"])],
                "icm_acc": [float(row["icm_ax"]), float(row["icm_ay"]), float(row["icm_az"])],
                "overrun": int(float(row["overrun"])),
            }
            im948_t_us = int(float(row["im948_t_us"]))
            im948_quat = [float(row["im948_qw"]), float(row["im948_qx"]), float(row["im948_qy"]), float(row["im948_qz"])]

        icm_rows.append(icm_row)
        if im948_t_us and im948_t_us != last_im948_t_us:
            im_rows.append(
                {
                    "capture_t_us": icm_row["capture_t_us"],
                    "im948_t_us": im948_t_us,
                    "im948_quat": im948_quat,
                    "overrun": icm_row["overrun"],
                }
            )
            last_im948_t_us = im948_t_us

    return icm_rows, im_rows


def make_quaternion_sign_continuous(quats: list[list[float]]) -> list[list[float]]:
    if not quats:
        return []
    out = [quats[0][:]]
    for quat in quats[1:]:
        prev = out[-1]
        dot = sum(a * b for a, b in zip(prev, quat))
        out.append([-x for x in quat] if dot < 0 else quat[:])
    return out


def quaternion_angle_error_deg(q1: Iterable[float], q2: Iterable[float]) -> float:
    dot = sum(a * b for a, b in zip(q1, q2))
    dot = max(-1.0, min(1.0, abs(dot)))
    return math.degrees(2.0 * math.acos(dot))


def summarize_rows(rows: list[dict[str, object]]) -> dict[str, float]:
    if not rows:
        return {}

    capture_times = [int(row["capture_t_us"]) for row in rows]
    dt_us = [capture_times[i] - capture_times[i - 1] for i in range(1, len(capture_times))]
    overruns = [int(row["overrun"]) for row in rows]

    return {
        "row_count": float(len(rows)),
        "capture_dt_us_mean": sum(dt_us) / len(dt_us) if dt_us else 0.0,
        "capture_dt_us_min": min(dt_us) if dt_us else 0.0,
        "capture_dt_us_max": max(dt_us) if dt_us else 0.0,
        "final_overrun": float(overruns[-1]) if overruns else 0.0,
    }


def rmse(values: Iterable[float]) -> float:
    vals = [float(v) for v in values]
    if not vals:
        return 0.0
    return math.sqrt(sum(v * v for v in vals) / len(vals))


def percentile(values: Iterable[float], p: float) -> float:
    vals = sorted(float(v) for v in values)
    if not vals:
        return 0.0
    if len(vals) == 1:
        return vals[0]
    rank = max(0.0, min(1.0, p / 100.0)) * (len(vals) - 1)
    low = math.floor(rank)
    high = math.ceil(rank)
    if low == high:
        return vals[low]
    w = rank - low
    return vals[low] * (1.0 - w) + vals[high] * w


def summarize_error_series(values: Iterable[float]) -> dict[str, float]:
    vals = [float(v) for v in values]
    if not vals:
        return {"mean": 0.0, "median": 0.0, "p95": 0.0, "max": 0.0, "rmse": 0.0}
    return {
        "mean": statistics.mean(vals),
        "median": statistics.median(vals),
        "p95": percentile(vals, 95.0),
        "max": max(vals),
        "rmse": rmse(vals),
    }
