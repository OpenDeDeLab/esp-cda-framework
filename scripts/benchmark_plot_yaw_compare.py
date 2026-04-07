#!/usr/bin/env python3

from __future__ import annotations

import argparse
import pathlib
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = pathlib.Path(__file__).resolve().parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from benchmark_metrics import load_benchmark_csv
from benchmark_replay import build_dataset, evaluate_algorithm_with_series


DEFAULT_SCENE = pathlib.Path("captures/benchmark_yaw_step_stop_40s_20260405_181141.csv")
DEFAULT_OUTPUT = pathlib.Path("captures/reports/yaw_compare_yaw_step_stop_2026-04-05.png")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Plot yaw comparison for IM948 vs selected algorithms.")
    parser.add_argument("--input", type=pathlib.Path, default=DEFAULT_SCENE)
    parser.add_argument("--output", type=pathlib.Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--show-initial-im948-line", action="store_true")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    rows = load_benchmark_csv(args.input)
    dataset = build_dataset(rows)

    vqf = evaluate_algorithm_with_series(
        dataset,
        "vqf",
        {
            "tauAcc": 4.0,
            "motionBiasEstEnabled": True,
            "restBiasEstEnabled": True,
            "gyro_lpf_alpha": 0.15,
            "output_quat_alpha": 0.15,
        },
    )
    madgwick = evaluate_algorithm_with_series(
        dataset,
        "madgwick",
        {
            "beta": 0.0055,
            "acc_lpf_alpha": 0.25,
            "output_quat_alpha": 0.15,
        },
    )

    t0 = dataset["reference_t_us"][0]
    time_s = [(t - t0) / 1e6 for t in dataset["reference_t_us"]]
    ref_yaw = [e[2] for e in vqf["reference_euler_deg"]]
    vqf_yaw = [e[2] - vqf["yaw_offset_deg"] for e in vqf["aligned_euler_deg"]]
    mad_yaw = [e[2] - madgwick["yaw_offset_deg"] for e in madgwick["aligned_euler_deg"]]

    args.output.parent.mkdir(parents=True, exist_ok=True)
    fig, ax = plt.subplots(figsize=(12, 5))
    ax.plot(time_s, ref_yaw, label="IM948 yaw", linewidth=2.2, color="#1f77b4", linestyle=":")
    ax.plot(time_s, vqf_yaw, label="VQF yaw", linewidth=1.8, color="#d62728")
    ax.plot(time_s, mad_yaw, label="Madgwick yaw", linewidth=1.8, color="#2ca02c")
    if args.show_initial_im948_line and ref_yaw:
        ax.axhline(
            y=ref_yaw[0],
            linestyle="--",
            linewidth=1.4,
            color="#1f77b4",
            alpha=0.65,
            label=f"IM948 start yaw ({ref_yaw[0]:.1f} deg)",
        )
    ax.set_title(f"Yaw Comparison: {args.input.name}")
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Yaw (deg)")
    ax.grid(True, alpha=0.3)
    ax.legend()
    fig.tight_layout()
    fig.savefig(args.output, dpi=180)
    plt.close(fig)

    print(f"saved {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
