#!/usr/bin/env python3

from __future__ import annotations

import argparse
import csv
import pathlib
import sys
import threading
import time

SCRIPT_DIR = pathlib.Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

from record_plotter_csv import capture_rows, csv_header, default_output_path


DEFAULT_SETTLE_A_SECONDS = 30.0
DEFAULT_MOVE_SECONDS = 5.0
DEFAULT_SETTLE_B_SECONDS = 30.0


def classify_phase(elapsed_s: float, settle_a_s: float, move_s: float, settle_b_s: float) -> str:
    if elapsed_s < settle_a_s:
        return "settle_a"
    if elapsed_s < settle_a_s + move_s:
        return "move_to_new_angle"
    if elapsed_s < settle_a_s + move_s + settle_b_s:
        return "settle_b"
    return "complete"


def write_guided_csv(output_path: pathlib.Path, rows: list[dict[str, object]], phase_names: list[str]) -> None:
    output_path.parent.mkdir(parents=True, exist_ok=True)
    if not rows:
        raise RuntimeError("No rows to write.")

    first_values = rows[0].get("values")
    if not isinstance(first_values, list):
        raise RuntimeError("Rows do not contain numeric value arrays.")

    header = csv_header(len(first_values)) + ["phase"]
    with output_path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(header)
        for row, phase in zip(rows, phase_names):
            values = row.get("values")
            if not isinstance(values, list):
                raise RuntimeError("Row values are malformed.")
            writer.writerow([row["host_time_iso"], row["host_time_us"], *values, phase])


def countdown(label: str, seconds: float) -> None:
    remaining = int(seconds)
    while remaining > 0:
        print(f"[{label}] {remaining}s remaining")
        time.sleep(1.0)
        remaining -= 1


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Guide and record a VQF yaw drift test session.")
    parser.add_argument("--port", default="/dev/cu.usbmodem1301")
    parser.add_argument("--baud", type=int, default=921600)
    parser.add_argument("--settle-a", type=float, default=DEFAULT_SETTLE_A_SECONDS)
    parser.add_argument("--move", type=float, default=DEFAULT_MOVE_SECONDS)
    parser.add_argument("--settle-b", type=float, default=DEFAULT_SETTLE_B_SECONDS)
    parser.add_argument("--output", type=pathlib.Path)
    parser.add_argument("--output-dir", type=pathlib.Path, default=pathlib.Path("captures"))
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    total_seconds = args.settle_a + args.move + args.settle_b
    output_path = args.output or default_output_path(args.output_dir).with_name(
        default_output_path(args.output_dir).stem + "_guided.csv"
    )

    capture_result: dict[str, object] = {}

    def capture_worker() -> None:
        rows, column_count = capture_rows(args.port, args.baud, total_seconds)
        capture_result["rows"] = rows
        capture_result["column_count"] = column_count

    worker = threading.Thread(target=capture_worker, daemon=True)

    print("Starting guided VQF yaw test.")
    print("Sequence: settle 30s -> move 5s -> settle 30s")
    print("Capture starts immediately.")
    worker.start()

    print("Phase 1: keep the board still.")
    countdown("settle_a", args.settle_a)
    print("Phase 2: rotate to the new angle smoothly and stop within the move window.")
    countdown("move_to_new_angle", args.move)
    print("Phase 3: keep the board still again.")
    countdown("settle_b", args.settle_b)

    worker.join()

    rows = capture_result["rows"]
    if not isinstance(rows, list) or not rows:
        raise RuntimeError("No rows captured.")

    start_us = int(rows[0]["host_time_us"])
    phase_names = []
    for row in rows:
        elapsed_s = (int(row["host_time_us"]) - start_us) / 1_000_000.0
        phase_names.append(classify_phase(elapsed_s, args.settle_a, args.move, args.settle_b))

    write_guided_csv(output_path, rows, phase_names)
    print(f"guided capture saved -> {output_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
