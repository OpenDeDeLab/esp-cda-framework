#!/usr/bin/env python3

from __future__ import annotations

import math
import copy
from pathlib import Path
from typing import Any

from benchmark_align import normalize_quaternion, quaternion_multiply, quaternion_to_euler_deg_zyx


DEG_TO_RAD = math.pi / 180.0


def _load_ahrs_filter(name: str):
    from ahrs.filters import AQUA, EKF, UKF, Madgwick, Mahony  # type: ignore

    if name == "AQUA":
        return AQUA
    if name == "EKF":
        return EKF
    if name == "UKF":
        return UKF
    if name == "Madgwick":
        return Madgwick
    if name == "Mahony":
        return Mahony
    raise ValueError(name)


def _load_local_pyvqf():
    import sys

    vqf_dir = Path("/Users/dede/Downloads/DeDeIMU-V4/_research/vqf/vqf")
    if str(vqf_dir) not in sys.path:
        sys.path.insert(0, str(vqf_dir))
    from pyvqf import PyVQF  # type: ignore

    return PyVQF


def quat_from_euler_zyx(roll: float, pitch: float, yaw: float) -> list[float]:
    cr = math.cos(roll * 0.5)
    sr = math.sin(roll * 0.5)
    cp = math.cos(pitch * 0.5)
    sp = math.sin(pitch * 0.5)
    cy = math.cos(yaw * 0.5)
    sy = math.sin(yaw * 0.5)
    return normalize_quaternion([
        cr * cp * cy + sr * sp * sy,
        sr * cp * cy - cr * sp * sy,
        cr * sp * cy + sr * cp * sy,
        cr * cp * sy - sr * sp * cy,
    ])


def quat_multiply_raw(q1: list[float], q2: list[float]) -> list[float]:
    w1, x1, y1, z1 = q1
    w2, x2, y2, z2 = q2
    return [
        w1*w2 - x1*x2 - y1*y2 - z1*z2,
        w1*x2 + x1*w2 + y1*z2 - z1*y2,
        w1*y2 - x1*z2 + y1*w2 + z1*x2,
        w1*z2 + x1*y2 - y1*x2 + z1*w2,
    ]


def integrate_gyro_step(q: list[float], gyr_radps: list[float], dt_s: float) -> list[float]:
    wx, wy, wz = gyr_radps
    omega = [0.0, wx, wy, wz]
    q_dot = quat_multiply_raw(q, omega)
    q_new = [q[i] + 0.5 * q_dot[i] * dt_s for i in range(4)]
    return normalize_quaternion(q_new)


def estimate_tilt_quaternion(acc_mps2: list[float]) -> list[float]:
    ax, ay, az = acc_mps2
    norm = math.sqrt(ax * ax + ay * ay + az * az)
    if norm == 0.0:
        return [1.0, 0.0, 0.0, 0.0]
    ax /= norm
    ay /= norm
    az /= norm
    roll = math.atan2(ay, az)
    pitch = math.atan2(-ax, math.sqrt(ay * ay + az * az))
    return quat_from_euler_zyx(roll, pitch, 0.0)


def low_pass_vector_series(values: list[list[float]], alpha: float) -> list[list[float]]:
    if not values:
        return []
    alpha = float(alpha)
    out = [values[0][:]]
    for current in values[1:]:
        prev = out[-1]
        out.append([
            prev[i] + alpha * (current[i] - prev[i])
            for i in range(len(current))
        ])
    return out


def apply_input_filters(icm_rows: list[dict[str, Any]], params: dict[str, Any]) -> list[dict[str, Any]]:
    rows = [copy.deepcopy(row) for row in icm_rows]
    if not rows:
        return rows

    if "gyro_lpf_alpha" in params:
        gyro_series = [row["icm_gyr"][:] for row in rows]
        gyro_filtered = low_pass_vector_series(gyro_series, float(params["gyro_lpf_alpha"]))
        for row, filtered in zip(rows, gyro_filtered):
            row["icm_gyr"] = filtered

    if "acc_lpf_alpha" in params:
        acc_series = [row["icm_acc"][:] for row in rows]
        acc_filtered = low_pass_vector_series(acc_series, float(params["acc_lpf_alpha"]))
        for row, filtered in zip(rows, acc_filtered):
            row["icm_acc"] = filtered

    return rows


def smooth_quaternion_series(quats: list[list[float]], alpha: float) -> list[list[float]]:
    if not quats:
        return []
    alpha = float(alpha)
    out = [normalize_quaternion(quats[0])]
    for quat in quats[1:]:
        q = normalize_quaternion(quat)
        prev = out[-1]
        if sum(a * b for a, b in zip(prev, q)) < 0:
            q = [-v for v in q]
        blended = [(1.0 - alpha) * prev[i] + alpha * q[i] for i in range(4)]
        out.append(normalize_quaternion(blended))
    return out


def quaternion_to_list(q: Any) -> list[float]:
    if isinstance(q, list):
        return q
    if isinstance(q, tuple):
        return list(q)
    try:
        return [float(v) for v in q]
    except TypeError:
        pass
    if hasattr(q, "to_array"):
        return [float(v) for v in q.to_array()]
    if all(hasattr(q, attr) for attr in ("w", "x", "y", "z")):
        return [float(q.w), float(q.x), float(q.y), float(q.z)]
    raise TypeError(f"unsupported quaternion type: {type(q)!r}")


def replay_integrator_bias(dataset: dict[str, Any], params: dict[str, Any]) -> dict[str, Any]:
    icm_rows = apply_input_filters(dataset["icm_rows"], params)
    q = estimate_tilt_quaternion(icm_rows[0]["icm_acc"]) if icm_rows else [1.0, 0.0, 0.0, 0.0]
    bias_dps = params.get("bias_dps", [0.0, 0.0, 0.0])
    quats: list[list[float]] = []
    eulers: list[list[float]] = []
    timestamps: list[int] = []
    prev_t = None
    for row in icm_rows:
        t_us = int(row["icm_t_us"])
        dt_s = ((t_us - prev_t) / 1e6) if prev_t is not None else 0.002
        prev_t = t_us
        gyr_dps = [row["icm_gyr"][i] - bias_dps[i] for i in range(3)]
        gyr_radps = [g * DEG_TO_RAD for g in gyr_dps]
        q = integrate_gyro_step(q, gyr_radps, dt_s)
        quats.append(q[:])
        eulers.append(quaternion_to_euler_deg_zyx(q))
        timestamps.append(t_us)
    if "output_quat_alpha" in params:
        quats = smooth_quaternion_series(quats, float(params["output_quat_alpha"]))
        eulers = [quaternion_to_euler_deg_zyx(q) for q in quats]
    return {"quat": quats, "euler_deg": eulers, "timestamps_us": timestamps, "meta": {"name": "integrator_bias", "params": params}}


def replay_complementary_filter(dataset: dict[str, Any], params: dict[str, Any]) -> dict[str, Any]:
    icm_rows = apply_input_filters(dataset["icm_rows"], params)
    q = estimate_tilt_quaternion(icm_rows[0]["icm_acc"]) if icm_rows else [1.0, 0.0, 0.0, 0.0]
    acc_gain = float(params.get("acc_gain", 0.02))
    quats: list[list[float]] = []
    eulers: list[list[float]] = []
    timestamps: list[int] = []
    prev_t = None
    for row in icm_rows:
        t_us = int(row["icm_t_us"])
        dt_s = ((t_us - prev_t) / 1e6) if prev_t is not None else 0.002
        prev_t = t_us
        gyr_radps = [g * DEG_TO_RAD for g in row["icm_gyr"]]
        q_gyro = integrate_gyro_step(q, gyr_radps, dt_s)
        e_gyro = quaternion_to_euler_deg_zyx(q_gyro)
        q_acc = estimate_tilt_quaternion(row["icm_acc"])
        e_acc = quaternion_to_euler_deg_zyx(q_acc)
        roll = (1.0 - acc_gain) * math.radians(e_gyro[0]) + acc_gain * math.radians(e_acc[0])
        pitch = (1.0 - acc_gain) * math.radians(e_gyro[1]) + acc_gain * math.radians(e_acc[1])
        yaw = math.radians(e_gyro[2])
        q = quat_from_euler_zyx(roll, pitch, yaw)
        quats.append(q[:])
        eulers.append(quaternion_to_euler_deg_zyx(q))
        timestamps.append(t_us)
    if "output_quat_alpha" in params:
        quats = smooth_quaternion_series(quats, float(params["output_quat_alpha"]))
        eulers = [quaternion_to_euler_deg_zyx(q) for q in quats]
    return {"quat": quats, "euler_deg": eulers, "timestamps_us": timestamps, "meta": {"name": "complementary_filter", "params": params}}


def replay_mahony(dataset: dict[str, Any], params: dict[str, Any]) -> dict[str, Any]:
    icm_rows = apply_input_filters(dataset["icm_rows"], params)
    q = estimate_tilt_quaternion(icm_rows[0]["icm_acc"]) if icm_rows else [1.0, 0.0, 0.0, 0.0]
    kp = float(params.get("kp", 0.5))
    ki = float(params.get("ki", 0.02))
    integral = [0.0, 0.0, 0.0]
    quats: list[list[float]] = []
    eulers: list[list[float]] = []
    timestamps: list[int] = []
    prev_t = None
    for row in icm_rows:
        t_us = int(row["icm_t_us"])
        dt_s = ((t_us - prev_t) / 1e6) if prev_t is not None else 0.002
        prev_t = t_us
        ax, ay, az = row["icm_acc"]
        norm = math.sqrt(ax * ax + ay * ay + az * az)
        if norm > 0.0:
            ax /= norm
            ay /= norm
            az /= norm
        qw, qx, qy, qz = q
        vx = 2.0 * (qx * qz - qw * qy)
        vy = 2.0 * (qw * qx + qy * qz)
        vz = qw * qw - qx * qx - qy * qy + qz * qz
        ex = ay * vz - az * vy
        ey = az * vx - ax * vz
        ez = ax * vy - ay * vx
        integral[0] += ki * ex * dt_s
        integral[1] += ki * ey * dt_s
        integral[2] += ki * ez * dt_s
        gx, gy, gz = [g * DEG_TO_RAD for g in row["icm_gyr"]]
        gx += kp * ex + integral[0]
        gy += kp * ey + integral[1]
        gz += kp * ez + integral[2]
        q = integrate_gyro_step(q, [gx, gy, gz], dt_s)
        quats.append(q[:])
        eulers.append(quaternion_to_euler_deg_zyx(q))
        timestamps.append(t_us)
    if "output_quat_alpha" in params:
        quats = smooth_quaternion_series(quats, float(params["output_quat_alpha"]))
        eulers = [quaternion_to_euler_deg_zyx(q) for q in quats]
    return {"quat": quats, "euler_deg": eulers, "timestamps_us": timestamps, "meta": {"name": "mahony", "params": params}}


def replay_madgwick(dataset: dict[str, Any], params: dict[str, Any]) -> dict[str, Any]:
    Madgwick = _load_ahrs_filter("Madgwick")
    beta = float(params.get("beta", 0.05))
    icm_rows = apply_input_filters(dataset["icm_rows"], params)
    q = estimate_tilt_quaternion(icm_rows[0]["icm_acc"]) if icm_rows else [1.0, 0.0, 0.0, 0.0]
    filt = Madgwick(gain=beta, q0=q)
    quats: list[list[float]] = []
    eulers: list[list[float]] = []
    timestamps: list[int] = []
    prev_t = None
    for row in icm_rows:
        t_us = int(row["icm_t_us"])
        dt_s = ((t_us - prev_t) / 1e6) if prev_t is not None else 0.002
        prev_t = t_us
        gyr_radps = [g * DEG_TO_RAD for g in row["icm_gyr"]]
        acc = row["icm_acc"]
        q = normalize_quaternion(filt.updateIMU(q=q, gyr=gyr_radps, acc=acc, dt=dt_s))
        quats.append(q[:])
        eulers.append(quaternion_to_euler_deg_zyx(q))
        timestamps.append(t_us)
    if "output_quat_alpha" in params:
        quats = smooth_quaternion_series(quats, float(params["output_quat_alpha"]))
        eulers = [quaternion_to_euler_deg_zyx(q) for q in quats]
    return {"quat": quats, "euler_deg": eulers, "timestamps_us": timestamps, "meta": {"name": "madgwick", "params": params}}


def replay_vqf(dataset: dict[str, Any], params: dict[str, Any]) -> dict[str, Any]:
    PyVQF = _load_local_pyvqf()
    import numpy as np  # type: ignore
    tau_acc = float(params.get("tauAcc", 3.0))
    motion_bias = bool(params.get("motionBiasEstEnabled", True))
    rest_bias = bool(params.get("restBiasEstEnabled", True))
    icm_rows = apply_input_filters(dataset["icm_rows"], params)
    vqf = PyVQF(0.002, tauAcc=tau_acc, motionBiasEstEnabled=motion_bias, restBiasEstEnabled=rest_bias,
                magDistRejectionEnabled=False)
    quats: list[list[float]] = []
    eulers: list[list[float]] = []
    timestamps: list[int] = []
    for row in icm_rows:
        gyr_radps = np.array([g * DEG_TO_RAD for g in row["icm_gyr"]], dtype=float)
        acc = np.array(row["icm_acc"], dtype=float)
        vqf.update(gyr_radps, acc)
        q = normalize_quaternion(vqf.getQuat6D())
        quats.append(q[:])
        eulers.append(quaternion_to_euler_deg_zyx(q))
        timestamps.append(int(row["icm_t_us"]))
    if "output_quat_alpha" in params:
        quats = smooth_quaternion_series(quats, float(params["output_quat_alpha"]))
        eulers = [quaternion_to_euler_deg_zyx(q) for q in quats]
    return {"quat": quats, "euler_deg": eulers, "timestamps_us": timestamps, "meta": {"name": "vqf", "params": params}}


def replay_aqua(dataset: dict[str, Any], params: dict[str, Any]) -> dict[str, Any]:
    AQUA = _load_ahrs_filter("AQUA")
    icm_rows = apply_input_filters(dataset["icm_rows"], params)
    q = estimate_tilt_quaternion(icm_rows[0]["icm_acc"]) if icm_rows else [1.0, 0.0, 0.0, 0.0]
    filt = AQUA(
        q0=q,
        frequency=500.0,
        frame=str(params.get("frame", "ENU")),
        alpha=float(params.get("alpha", 0.01)),
        beta=float(params.get("beta", 0.01)),
        adaptive=bool(params.get("adaptive", False)),
    )
    quats: list[list[float]] = []
    eulers: list[list[float]] = []
    timestamps: list[int] = []
    prev_t = None
    for row in icm_rows:
        t_us = int(row["icm_t_us"])
        dt_s = ((t_us - prev_t) / 1e6) if prev_t is not None else 0.002
        prev_t = t_us
        gyr_radps = [g * DEG_TO_RAD for g in row["icm_gyr"]]
        acc = row["icm_acc"]
        q = normalize_quaternion(quaternion_to_list(filt.updateIMU(q, gyr=gyr_radps, acc=acc, dt=dt_s)))
        quats.append(q[:])
        eulers.append(quaternion_to_euler_deg_zyx(q))
        timestamps.append(t_us)
    if "output_quat_alpha" in params:
        quats = smooth_quaternion_series(quats, float(params["output_quat_alpha"]))
        eulers = [quaternion_to_euler_deg_zyx(q) for q in quats]
    return {"quat": quats, "euler_deg": eulers, "timestamps_us": timestamps, "meta": {"name": "aqua", "params": params}}


def replay_ekf(dataset: dict[str, Any], params: dict[str, Any]) -> dict[str, Any]:
    EKF = _load_ahrs_filter("EKF")
    import numpy as np  # type: ignore
    icm_rows = apply_input_filters(dataset["icm_rows"], params)
    q = estimate_tilt_quaternion(icm_rows[0]["icm_acc"]) if icm_rows else [1.0, 0.0, 0.0, 0.0]
    kwargs = {
        "frequency": 500.0,
        "frame": str(params.get("frame", "ENU")),
        "q0": q,
    }
    if "noises" in params:
        kwargs["noises"] = params["noises"]
    filt = EKF(**kwargs)
    quats: list[list[float]] = []
    eulers: list[list[float]] = []
    timestamps: list[int] = []
    prev_t = None
    for row in icm_rows:
        t_us = int(row["icm_t_us"])
        dt_s = ((t_us - prev_t) / 1e6) if prev_t is not None else 0.002
        prev_t = t_us
        gyr_radps = [g * DEG_TO_RAD for g in row["icm_gyr"]]
        acc = row["icm_acc"]
        q_in = np.array(q, dtype=float)
        q = normalize_quaternion(quaternion_to_list(filt.update(q_in, gyr=gyr_radps, acc=acc, dt=dt_s)))
        quats.append(q[:])
        eulers.append(quaternion_to_euler_deg_zyx(q))
        timestamps.append(t_us)
    if "output_quat_alpha" in params:
        quats = smooth_quaternion_series(quats, float(params["output_quat_alpha"]))
        eulers = [quaternion_to_euler_deg_zyx(q) for q in quats]
    return {"quat": quats, "euler_deg": eulers, "timestamps_us": timestamps, "meta": {"name": "ekf", "params": params}}


def replay_ukf(dataset: dict[str, Any], params: dict[str, Any]) -> dict[str, Any]:
    UKF = _load_ahrs_filter("UKF")
    import numpy as np  # type: ignore
    icm_rows = apply_input_filters(dataset["icm_rows"], params)
    q = estimate_tilt_quaternion(icm_rows[0]["icm_acc"]) if icm_rows else [1.0, 0.0, 0.0, 0.0]
    filt = UKF(
        frequency=500.0,
        q0=q,
        alpha=float(params.get("alpha", 1e-3)),
        beta=float(params.get("beta", 2.0)),
        kappa=float(params.get("kappa", 0.0)),
    )
    quats: list[list[float]] = []
    eulers: list[list[float]] = []
    timestamps: list[int] = []
    prev_t = None
    for row in icm_rows:
        t_us = int(row["icm_t_us"])
        dt_s = ((t_us - prev_t) / 1e6) if prev_t is not None else 0.002
        prev_t = t_us
        gyr_radps = [g * DEG_TO_RAD for g in row["icm_gyr"]]
        acc = row["icm_acc"]
        q_in = np.array(q, dtype=float)
        q = normalize_quaternion(quaternion_to_list(filt.update(q_in, gyr=gyr_radps, acc=acc, dt=dt_s)))
        quats.append(q[:])
        eulers.append(quaternion_to_euler_deg_zyx(q))
        timestamps.append(t_us)
    if "output_quat_alpha" in params:
        quats = smooth_quaternion_series(quats, float(params["output_quat_alpha"]))
        eulers = [quaternion_to_euler_deg_zyx(q) for q in quats]
    return {"quat": quats, "euler_deg": eulers, "timestamps_us": timestamps, "meta": {"name": "ukf", "params": params}}


def replay_algorithm(name: str, dataset: dict[str, Any], params: dict[str, Any]) -> dict[str, Any]:
    if name == "aqua":
        return replay_aqua(dataset, params)
    if name == "ekf":
        return replay_ekf(dataset, params)
    if name == "ukf":
        return replay_ukf(dataset, params)
    if name == "integrator_bias":
        return replay_integrator_bias(dataset, params)
    if name == "complementary_filter":
        return replay_complementary_filter(dataset, params)
    if name == "mahony":
        return replay_mahony(dataset, params)
    if name == "madgwick":
        return replay_madgwick(dataset, params)
    if name == "vqf":
        return replay_vqf(dataset, params)
    raise ValueError(f"unknown algorithm: {name}")
