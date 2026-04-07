#!/usr/bin/env python3

from __future__ import annotations

from copy import deepcopy
from typing import Any


def align_icm_axes_to_im948(icm_rows: list[dict[str, Any]]) -> list[dict[str, Any]]:
    """Rotate ICM rows into the IM948 frame using the colleague-provided -90 deg Z mapping.

    IM948_x = +ICM_y
    IM948_y = -ICM_x
    IM948_z = +ICM_z
    """
    aligned = deepcopy(icm_rows)
    for row in aligned:
        gx, gy, gz = row["icm_gyr"]
        ax, ay, az = row["icm_acc"]
        row["icm_gyr"] = [gy, -gx, gz]
        row["icm_acc"] = [ay, -ax, az]
    return aligned


def estimate_gyro_bias_dps(icm_rows: list[dict[str, Any]], static_seconds: float = 1.0) -> list[float]:
    if not icm_rows:
        return [0.0, 0.0, 0.0]
    start_us = int(icm_rows[0]["icm_t_us"])
    limit_us = start_us + int(static_seconds * 1_000_000.0)
    static_rows = [row for row in icm_rows if int(row["icm_t_us"]) <= limit_us]
    if not static_rows:
        static_rows = [icm_rows[0]]
    count = float(len(static_rows))
    return [
        sum(float(row["icm_gyr"][axis]) for row in static_rows) / count
        for axis in range(3)
    ]


def apply_gyro_bias_correction(icm_rows: list[dict[str, Any]], bias_dps: list[float]) -> list[dict[str, Any]]:
    corrected = deepcopy(icm_rows)
    for row in corrected:
        row["icm_gyr"] = [
            float(row["icm_gyr"][i]) - float(bias_dps[i])
            for i in range(3)
        ]
    return corrected


def preprocess_icm_rows_guide_v1(
    icm_rows: list[dict[str, Any]],
    static_seconds: float = 1.0,
) -> tuple[list[dict[str, Any]], list[float]]:
    aligned = align_icm_axes_to_im948(icm_rows)
    bias_dps = estimate_gyro_bias_dps(aligned, static_seconds=static_seconds)
    corrected = apply_gyro_bias_correction(aligned, bias_dps)
    return corrected, bias_dps
