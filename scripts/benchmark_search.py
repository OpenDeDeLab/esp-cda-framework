#!/usr/bin/env python3

from __future__ import annotations

import itertools
from pathlib import Path
from typing import Any

from benchmark_dataset_checks import summarize_dataset
from benchmark_metrics import load_benchmark_csv
from benchmark_replay import (
    build_dataset,
    default_params_for_algorithm,
    evaluate_algorithm,
    expected_seconds_from_name,
)


def parameter_grid_for_algorithm(name: str) -> list[dict[str, Any]]:
    if name == "aqua":
        grid = []
        for alpha, beta, adaptive in itertools.product([0.002, 0.01, 0.05], [0.002, 0.01, 0.05], [False, True]):
            grid.append({"alpha": alpha, "beta": beta, "adaptive": adaptive, "frame": "ENU"})
        return grid
    if name == "ekf":
        return [
            {"frame": "ENU"},
            {"frame": "ENU", "noises": [0.3**2, 0.5**2, 0.8**2]},
            {"frame": "ENU", "noises": [0.1**2, 0.3**2, 0.5**2]},
        ]
    if name == "ukf":
        return [
            {"alpha": alpha, "beta": beta, "kappa": kappa}
            for alpha, beta, kappa in itertools.product([1e-3, 0.01, 0.05], [2.0], [0.0, 1.0])
        ]
    if name == "integrator_bias":
        return [{"bias_dps": [0.0, 0.0, 0.0]}]
    if name == "complementary_filter":
        return [{"acc_gain": v} for v in [0.005, 0.01, 0.02, 0.05, 0.1]]
    if name == "mahony":
        return [
            {"kp": kp, "ki": ki}
            for kp, ki in itertools.product([0.1, 0.2, 0.5, 1.0, 2.0], [0.0, 0.01, 0.02, 0.05, 0.1])
        ]
    if name == "madgwick":
        return [{"beta": beta} for beta in [0.005, 0.01, 0.02, 0.05, 0.1, 0.2]]
    if name == "vqf":
        grid = []
        for tau_acc, motion_bias, rest_bias in itertools.product(
            [0.7, 1.5, 3.0, 6.0, 10.0], [True, False], [True, False]
        ):
            grid.append(
                {
                    "tauAcc": tau_acc,
                    "motionBiasEstEnabled": motion_bias,
                    "restBiasEstEnabled": rest_bias,
                }
            )
        return grid
    return [default_params_for_algorithm(name)]


def search_downsample_config(algorithm_name: str) -> dict[str, int]:
    if algorithm_name in {"complementary_filter", "mahony", "madgwick", "vqf", "aqua", "ekf", "ukf"}:
        return {"icm_step": 2, "ref_step": 1}
    return {"icm_step": 1, "ref_step": 1}


def overall_score(evaluation: dict[str, Any]) -> float:
    quat = evaluation["quaternion"]
    return (
        0.40 * quat["mean"]
        + 0.10 * quat["p95"]
        + 0.20 * evaluation["yaw_rmse_deg"]
        + 0.15 * evaluation["static_drift_deg_per_s"]
        + 0.15 * max(evaluation["roll_rmse_deg"], evaluation["pitch_rmse_deg"])
    )


def prepare_scene_bundles(
    csv_paths: list[Path],
    preprocess_mode: str = "legacy",
    static_bias_seconds: float = 1.0,
) -> list[dict[str, Any]]:
    bundles: list[dict[str, Any]] = []
    for path in csv_paths:
        rows = load_benchmark_csv(path)
        qa = summarize_dataset(rows, expected_seconds=expected_seconds_from_name(path))
        if not qa["usable"]:
            continue
        bundles.append(
            {
                "path": path,
                "rows": rows,
                "qa": qa,
                "dataset": build_dataset(
                    rows,
                    preprocess_mode=preprocess_mode,
                    static_bias_seconds=static_bias_seconds,
                ),
            }
        )
    return bundles


def reduce_dataset_for_search(dataset: dict[str, Any], icm_step: int = 1, ref_step: int = 1) -> dict[str, Any]:
    icm_step = max(1, int(icm_step))
    ref_step = max(1, int(ref_step))
    return {
        "icm_rows": dataset["icm_rows"][::icm_step],
        "reference_t_us": dataset["reference_t_us"][::ref_step],
        "reference_quat": dataset["reference_quat"][::ref_step],
        "reference_euler_deg": dataset["reference_euler_deg"][::ref_step],
    }


def evaluate_algorithm_on_bundles(algorithm_name: str, params: dict[str, Any], bundles: list[dict[str, Any]]) -> dict[str, Any]:
    per_scene: list[dict[str, Any]] = []
    for bundle in bundles:
        evaluation = evaluate_algorithm(bundle["dataset"], algorithm_name, params)
        evaluation["scene"] = bundle["path"].name
        per_scene.append(evaluation)

    if not per_scene:
        return {
            "algorithm": algorithm_name,
            "params": params,
            "scene_count": 0,
            "overall_score": float("inf"),
            "per_scene": [],
        }

    avg = lambda key: sum(item[key] for item in per_scene) / len(per_scene)
    avg_quat_mean = sum(item["quaternion"]["mean"] for item in per_scene) / len(per_scene)
    avg_quat_p95 = sum(item["quaternion"]["p95"] for item in per_scene) / len(per_scene)
    aggregate = {
        "algorithm": algorithm_name,
        "params": params,
        "scene_count": len(per_scene),
        "quat_mean_avg": avg_quat_mean,
        "quat_p95_avg": avg_quat_p95,
        "roll_rmse_avg": avg("roll_rmse_deg"),
        "pitch_rmse_avg": avg("pitch_rmse_deg"),
        "yaw_rmse_avg": avg("yaw_rmse_deg"),
        "drift_avg": avg("static_drift_deg_per_s"),
        "per_scene": per_scene,
    }
    aggregate["overall_score"] = overall_score(
        {
            "quaternion": {"mean": aggregate["quat_mean_avg"], "p95": aggregate["quat_p95_avg"]},
            "yaw_rmse_deg": aggregate["yaw_rmse_avg"],
            "static_drift_deg_per_s": aggregate["drift_avg"],
            "roll_rmse_deg": aggregate["roll_rmse_avg"],
            "pitch_rmse_deg": aggregate["pitch_rmse_avg"],
        }
    )
    return aggregate


def search_best_parameters(
    algorithm_name: str,
    csv_paths: list[Path],
    preprocess_mode: str = "legacy",
    static_bias_seconds: float = 1.0,
) -> dict[str, Any]:
    bundles = prepare_scene_bundles(
        csv_paths,
        preprocess_mode=preprocess_mode,
        static_bias_seconds=static_bias_seconds,
    )
    return search_best_parameters_on_bundles(algorithm_name, bundles)


def search_best_parameters_on_bundles(algorithm_name: str, bundles: list[dict[str, Any]]) -> dict[str, Any]:
    downsample = search_downsample_config(algorithm_name)
    search_bundles = [
        {
            **bundle,
            "dataset": reduce_dataset_for_search(
                bundle["dataset"], downsample["icm_step"], downsample["ref_step"]
            ),
        }
        for bundle in bundles
    ]

    best = None
    for params in parameter_grid_for_algorithm(algorithm_name):
        result = evaluate_algorithm_on_bundles(algorithm_name, params, search_bundles)
        if best is None or result["overall_score"] < best["search_result"]["overall_score"]:
            best = {"params": params, "search_result": result}
    if best is None:
        return {
            "algorithm": algorithm_name,
            "params": {},
            "scene_count": 0,
            "overall_score": float("inf"),
            "per_scene": [],
        }

    final_result = evaluate_algorithm_on_bundles(algorithm_name, best["params"], bundles)
    final_result["search_overall_score"] = best["search_result"]["overall_score"]
    final_result["search_downsample"] = downsample
    return final_result


def empty_search_result(algorithm_name: str) -> dict[str, Any]:
    return {
        "algorithm": algorithm_name,
        "params": {},
        "scene_count": 0,
        "overall_score": float("inf"),
        "per_scene": [],
    }
