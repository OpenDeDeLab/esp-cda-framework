#!/usr/bin/env python3

from __future__ import annotations

import argparse
import pathlib
import re
from typing import Any

from benchmark_align import (
    apply_fixed_time_shift_us,
    apply_quaternion_alignment,
    estimate_segment_yaw_offset_deg,
    make_quaternion_sign_continuous,
    quaternion_to_euler_deg_zyx,
    sample_previous_by_time,
    solve_alignment_and_delay,
)
from benchmark_algorithms import replay_algorithm
from benchmark_dataset_checks import summarize_dataset
from benchmark_metrics import (
    load_benchmark_csv,
    quaternion_angle_error_deg,
    rmse,
    split_streams,
    summarize_error_series,
    summarize_rows,
)
from benchmark_preprocess import preprocess_icm_rows_guide_v1


DEFAULT_ALGORITHMS = ["integrator_bias", "complementary_filter", "mahony", "aqua", "ekf", "ukf"]


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Replay and summarize ICM42688 vs IM948 benchmark data.")
    parser.add_argument("input_csv", type=pathlib.Path, nargs="+")
    parser.add_argument("--algorithms", nargs="*", default=DEFAULT_ALGORITHMS)
    parser.add_argument("--preprocess", choices=["legacy", "guide_v1"], default="legacy")
    parser.add_argument("--static-bias-seconds", type=float, default=1.0)
    return parser.parse_args()


def expected_seconds_from_name(path: pathlib.Path) -> float | None:
    match = re.search(r"(\d+)s", path.stem)
    return float(match.group(1)) if match else None


def build_dataset(
    rows: list[dict[str, object]],
    preprocess_mode: str = "legacy",
    static_bias_seconds: float = 1.0,
) -> dict[str, Any]:
    icm_rows, im_rows = split_streams(rows)
    gyro_bias_dps = [0.0, 0.0, 0.0]
    if preprocess_mode == "guide_v1":
        icm_rows, gyro_bias_dps = preprocess_icm_rows_guide_v1(
            icm_rows, static_seconds=static_bias_seconds
        )
    im_quats = make_quaternion_sign_continuous([row["im948_quat"] for row in im_rows])
    ref_timestamps = [int(row["im948_t_us"]) for row in im_rows]
    ref_eulers = [quaternion_to_euler_deg_zyx(q) for q in im_quats]
    return {
        "icm_rows": icm_rows,
        "reference_t_us": ref_timestamps,
        "reference_quat": im_quats,
        "reference_euler_deg": ref_eulers,
        "preprocess_mode": preprocess_mode,
        "icm_gyro_bias_dps": gyro_bias_dps,
    }


def evaluate_algorithm_with_series(dataset: dict[str, Any], algorithm_name: str, params: dict[str, Any]) -> dict[str, Any]:
    result = replay_algorithm(algorithm_name, dataset, params)
    algo_quats = make_quaternion_sign_continuous(result["quat"])
    algo_ts = result["timestamps_us"]
    ref_ts = dataset["reference_t_us"]
    ref_quats = dataset["reference_quat"]
    ref_eulers = dataset["reference_euler_deg"]

    tau_step_us = int(params.get("_tau_step_us", 5000))
    q_align, tau_us = solve_alignment_and_delay(
        algo_ts,
        algo_quats,
        ref_ts,
        ref_quats,
        range(-50000, 50001, tau_step_us),
        iterations=2,
    )
    shifted_ts = apply_fixed_time_shift_us(algo_ts, tau_us)
    sampled_quats = sample_previous_by_time(shifted_ts, algo_quats, ref_ts)
    aligned_quats = apply_quaternion_alignment(q_align, sampled_quats)
    aligned_eulers = [quaternion_to_euler_deg_zyx(q) for q in aligned_quats]

    quat_errs = [quaternion_angle_error_deg(qr, qa) for qr, qa in zip(ref_quats, aligned_quats)]

    yaw_offset = estimate_segment_yaw_offset_deg(ref_eulers, aligned_eulers)
    roll_err = [a[0] - r[0] for a, r in zip(aligned_eulers, ref_eulers)]
    pitch_err = [a[1] - r[1] for a, r in zip(aligned_eulers, ref_eulers)]
    yaw_err = [(a[2] - yaw_offset) - r[2] for a, r in zip(aligned_eulers, ref_eulers)]

    duration_s = max((ref_ts[-1] - ref_ts[0]) / 1e6, 1e-6) if len(ref_ts) > 1 else 1.0
    static_drift_deg_per_s = abs(yaw_err[-1] - yaw_err[0]) / duration_s if yaw_err else 0.0

    return {
        "algorithm": algorithm_name,
        "params": params,
        "tau_us": tau_us,
        "q_align": q_align,
        "quaternion": summarize_error_series(quat_errs),
        "roll_rmse_deg": rmse(roll_err),
        "pitch_rmse_deg": rmse(pitch_err),
        "yaw_rmse_deg": rmse(yaw_err),
        "static_drift_deg_per_s": static_drift_deg_per_s,
        "sample_count": len(ref_ts),
        "aligned_quat": aligned_quats,
        "aligned_euler_deg": aligned_eulers,
        "reference_quat": ref_quats,
        "reference_euler_deg": ref_eulers,
        "reference_t_us": ref_ts,
        "yaw_offset_deg": yaw_offset,
    }


def evaluate_algorithm(dataset: dict[str, Any], algorithm_name: str, params: dict[str, Any]) -> dict[str, Any]:
    return evaluate_algorithm_with_series(dataset, algorithm_name, params)


def default_params_for_algorithm(name: str) -> dict[str, Any]:
    if name == "aqua":
        return {"alpha": 0.01, "beta": 0.01, "adaptive": False, "frame": "ENU"}
    if name == "ekf":
        return {"frame": "ENU"}
    if name == "ukf":
        return {"alpha": 1e-3, "beta": 2.0, "kappa": 0.0}
    if name == "integrator_bias":
        return {"bias_dps": [0.0, 0.0, 0.0]}
    if name == "complementary_filter":
        return {"acc_gain": 0.02}
    if name == "mahony":
        return {"kp": 0.5, "ki": 0.02}
    return {}


def print_scene_report(path: pathlib.Path, rows: list[dict[str, object]], algorithms: list[str]) -> None:
    expected_seconds = expected_seconds_from_name(path)
    qa_summary = summarize_dataset(rows, expected_seconds=expected_seconds)
    print(f"\n=== Scene: {path.name} ===")
    for key, value in qa_summary.items():
        print(f"{key}: {value}")
    if not qa_summary["usable"]:
        print("scene_skipped: dataset did not pass hard gates")
        return

    dataset = build_dataset(rows)
    rankings: list[tuple[float, dict[str, Any]]] = []
    for name in algorithms:
        evaluation = evaluate_algorithm(dataset, name, default_params_for_algorithm(name))
        rankings.append((evaluation["quaternion"]["mean"], evaluation))

    rankings.sort(key=lambda item: item[0])
    for _, evaluation in rankings:
        q = evaluation["quaternion"]
        print(
            f"algorithm={evaluation['algorithm']} "
            f"tau_us={evaluation['tau_us']} "
            f"quat_mean_deg={q['mean']:.3f} "
            f"quat_p95_deg={q['p95']:.3f} "
            f"roll_rmse_deg={evaluation['roll_rmse_deg']:.3f} "
            f"pitch_rmse_deg={evaluation['pitch_rmse_deg']:.3f} "
            f"yaw_rmse_deg={evaluation['yaw_rmse_deg']:.3f} "
            f"static_drift_deg_per_s={evaluation['static_drift_deg_per_s']:.4f}"
        )


def main() -> int:
    args = parse_args()
    for input_csv in args.input_csv:
        rows = load_benchmark_csv(input_csv)
        bench_summary = summarize_rows(rows)
        print(f"\n=== Benchmark Summary ({input_csv.name}) ===")
        for key, value in bench_summary.items():
            print(f"{key}: {value}")
        expected_seconds = expected_seconds_from_name(input_csv)
        qa_summary = summarize_dataset(rows, expected_seconds=expected_seconds)
        print(f"\n=== Scene: {input_csv.name} ===")
        for key, value in qa_summary.items():
            print(f"{key}: {value}")
        if not qa_summary["usable"]:
            print("scene_skipped: dataset did not pass hard gates")
            continue

        dataset = build_dataset(
            rows,
            preprocess_mode=args.preprocess,
            static_bias_seconds=args.static_bias_seconds,
        )
        print(f"preprocess_mode: {dataset['preprocess_mode']}")
        print(f"icm_gyro_bias_dps: {dataset['icm_gyro_bias_dps']}")

        rankings: list[tuple[float, dict[str, Any]]] = []
        for name in args.algorithms:
            evaluation = evaluate_algorithm(dataset, name, default_params_for_algorithm(name))
            rankings.append((evaluation["quaternion"]["mean"], evaluation))

        rankings.sort(key=lambda item: item[0])
        for _, evaluation in rankings:
            q = evaluation["quaternion"]
            print(
                f"algorithm={evaluation['algorithm']} "
                f"tau_us={evaluation['tau_us']} "
                f"quat_mean_deg={q['mean']:.3f} "
                f"quat_p95_deg={q['p95']:.3f} "
                f"roll_rmse_deg={evaluation['roll_rmse_deg']:.3f} "
                f"pitch_rmse_deg={evaluation['pitch_rmse_deg']:.3f} "
                f"yaw_rmse_deg={evaluation['yaw_rmse_deg']:.3f} "
                f"static_drift_deg_per_s={evaluation['static_drift_deg_per_s']:.4f}"
            )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
