#!/usr/bin/env python3

from __future__ import annotations

from pathlib import Path
from typing import Any


def render_search_report(results: list[dict[str, Any]]) -> str:
    lines = [
        "# Benchmark Search Report",
        "",
        "| Algorithm | Score | Quat Mean Avg | Quat P95 Avg | Roll RMSE Avg | Pitch RMSE Avg | Yaw RMSE Avg | Drift Avg | Params |",
        "| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |",
    ]
    for item in sorted(results, key=lambda x: x["overall_score"]):
        lines.append(
            "| {algorithm} | {score:.3f} | {quat_mean:.3f} | {quat_p95:.3f} | {roll:.3f} | {pitch:.3f} | {yaw:.3f} | {drift:.4f} | `{params}` |".format(
                algorithm=item["algorithm"],
                score=item["overall_score"],
                quat_mean=item.get("quat_mean_avg", 0.0),
                quat_p95=item.get("quat_p95_avg", 0.0),
                roll=item.get("roll_rmse_avg", 0.0),
                pitch=item.get("pitch_rmse_avg", 0.0),
                yaw=item.get("yaw_rmse_avg", 0.0),
                drift=item.get("drift_avg", 0.0),
                params=item.get("params", {}),
            )
        )
    return "\n".join(lines) + "\n"


def write_search_report(output_path: Path, results: list[dict[str, Any]]) -> None:
    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(render_search_report(results), encoding="utf-8")
