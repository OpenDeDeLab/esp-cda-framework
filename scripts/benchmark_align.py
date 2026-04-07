#!/usr/bin/env python3

from __future__ import annotations

import math
from typing import Callable, Iterable


def normalize_quaternion(q: Iterable[float]) -> list[float]:
    q = [float(x) for x in q]
    norm = math.sqrt(sum(v * v for v in q))
    if norm == 0:
        return [1.0, 0.0, 0.0, 0.0]
    return [v / norm for v in q]


def quaternion_conjugate(q: Iterable[float]) -> list[float]:
    w, x, y, z = [float(v) for v in q]
    return [w, -x, -y, -z]


def quaternion_multiply(q1: Iterable[float], q2: Iterable[float]) -> list[float]:
    w1, x1, y1, z1 = [float(v) for v in q1]
    w2, x2, y2, z2 = [float(v) for v in q2]
    return normalize_quaternion([
        w1*w2 - x1*x2 - y1*y2 - z1*z2,
        w1*x2 + x1*w2 + y1*z2 - z1*y2,
        w1*y2 - x1*z2 + y1*w2 + z1*x2,
        w1*z2 + x1*y2 - y1*x2 + z1*w2,
    ])


def quaternion_angle_error_deg(q1: Iterable[float], q2: Iterable[float]) -> float:
    dot = sum(float(a) * float(b) for a, b in zip(q1, q2))
    dot = max(-1.0, min(1.0, abs(dot)))
    return math.degrees(2.0 * math.acos(dot))


def make_quaternion_sign_continuous(quats: list[list[float]]) -> list[list[float]]:
    if not quats:
        return []
    out = [normalize_quaternion(quats[0])]
    for quat in quats[1:]:
        q = normalize_quaternion(quat)
        dot = sum(a * b for a, b in zip(out[-1], q))
        out.append([-v for v in q] if dot < 0 else q)
    return out


def apply_fixed_time_shift_us(timestamps_us: list[int], tau_us: int) -> list[int]:
    return [int(t + tau_us) for t in timestamps_us]


def search_constant_delay_us(candidate_us: Iterable[int], score_fn: Callable[[int], float]) -> tuple[int, float]:
    best_tau = None
    best_score = None
    for tau in candidate_us:
        score = score_fn(int(tau))
        if best_score is None or score < best_score:
            best_tau = int(tau)
            best_score = float(score)
    return (best_tau or 0), (best_score or 0.0)


def estimate_fixed_alignment_quaternion(reference_quats: list[list[float]], candidate_quats: list[list[float]]) -> list[float]:
    if not reference_quats or not candidate_quats:
        return [1.0, 0.0, 0.0, 0.0]
    q_ref = normalize_quaternion(reference_quats[0])
    q_cand = normalize_quaternion(candidate_quats[0])
    return quaternion_multiply(q_ref, quaternion_conjugate(q_cand))


def apply_quaternion_alignment(q_align: Iterable[float], quats: list[list[float]]) -> list[list[float]]:
    q_align = normalize_quaternion(q_align)
    return [quaternion_multiply(q_align, q) for q in quats]


def quaternion_to_euler_deg_zyx(q: Iterable[float]) -> list[float]:
    w, x, y, z = normalize_quaternion(q)
    sinr_cosp = 2.0 * (w * x + y * z)
    cosr_cosp = 1.0 - 2.0 * (x * x + y * y)
    roll = math.atan2(sinr_cosp, cosr_cosp)

    sinp = 2.0 * (w * y - z * x)
    if abs(sinp) >= 1.0:
        pitch = math.copysign(math.pi / 2.0, sinp)
    else:
        pitch = math.asin(sinp)

    siny_cosp = 2.0 * (w * z + x * y)
    cosy_cosp = 1.0 - 2.0 * (y * y + z * z)
    yaw = math.atan2(siny_cosp, cosy_cosp)
    return [math.degrees(roll), math.degrees(pitch), math.degrees(yaw)]


def sample_previous_by_time(
    source_timestamps_us: list[int], source_values: list[list[float]], target_timestamps_us: list[int]
) -> list[list[float]]:
    if not source_timestamps_us or not source_values:
        return []
    out: list[list[float]] = []
    idx = 0
    last_value = source_values[0]
    for target_t in target_timestamps_us:
        while idx + 1 < len(source_timestamps_us) and source_timestamps_us[idx + 1] <= target_t:
            idx += 1
            last_value = source_values[idx]
        out.append(last_value[:])
    return out


def estimate_segment_yaw_offset_deg(reference_eulers: list[list[float]], candidate_eulers: list[list[float]]) -> float:
    if not reference_eulers or not candidate_eulers:
        return 0.0
    return float(candidate_eulers[0][2] - reference_eulers[0][2])


def solve_alignment_and_delay(
    algo_timestamps_us: list[int],
    algo_quats: list[list[float]],
    ref_timestamps_us: list[int],
    ref_quats: list[list[float]],
    tau_candidates_us: Iterable[int],
    iterations: int = 2,
) -> tuple[list[float], int]:
    q_align = [1.0, 0.0, 0.0, 0.0]
    tau_us = 0
    ref_quats = make_quaternion_sign_continuous(ref_quats)
    algo_quats = make_quaternion_sign_continuous(algo_quats)

    search_stride = max(1, len(ref_timestamps_us) // 1000)
    ref_ts_search = ref_timestamps_us[::search_stride]
    ref_quats_search = ref_quats[::search_stride]

    for _ in range(max(1, iterations)):
        def score_tau(candidate_tau_us: int) -> float:
            shifted = apply_fixed_time_shift_us(algo_timestamps_us, candidate_tau_us)
            sampled = sample_previous_by_time(shifted, algo_quats, ref_ts_search)
            if not sampled:
                return float("inf")
            aligned = apply_quaternion_alignment(q_align, sampled)
            errs = [quaternion_angle_error_deg(qr, qa) for qr, qa in zip(ref_quats_search, aligned)]
            return sum(errs) / len(errs)

        tau_us, _ = search_constant_delay_us(tau_candidates_us, score_tau)
        shifted = apply_fixed_time_shift_us(algo_timestamps_us, tau_us)
        sampled = sample_previous_by_time(shifted, algo_quats, ref_timestamps_us)
        q_align = estimate_fixed_alignment_quaternion(ref_quats, sampled)

    return q_align, tau_us
