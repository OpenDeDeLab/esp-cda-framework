#!/usr/bin/env python3

from __future__ import annotations

import argparse
import datetime as dt
import pathlib
import struct
import sys
import time
import zlib

from record_plotter_csv import default_output_path, serial, write_rows_to_csv


EXPECTED_COLUMN_COUNT = 14
DEFAULT_SETTLE_SECONDS = 3.0
PACKET_MAGIC = b"BMK1"
PACKET_PAYLOAD_STRUCT = struct.Struct("<4sQQffffffQffffI")
PACKET_STRUCT = struct.Struct("<4sQQffffffQffffII")


def default_benchmark_output_path(output_dir: pathlib.Path, scene: str) -> pathlib.Path:
    base = default_output_path(output_dir)
    return base.with_name(base.stem.replace("serial_capture", f"benchmark_{scene}") + base.suffix)


def extract_benchmark_packets_from_chunks(
    chunks: list[bytes], pending: bytes = b""
) -> tuple[list[dict[str, object]], bytes]:
    packets: list[dict[str, object]] = []
    buffer = pending + b"".join(chunks)
    cursor = 0

    while True:
        if len(buffer) - cursor < PACKET_STRUCT.size:
            return packets, buffer[cursor:]

        aligned = False
        if buffer[cursor : cursor + 4] == PACKET_MAGIC:
            payload = buffer[cursor : cursor + PACKET_PAYLOAD_STRUCT.size]
            packet_bytes = buffer[cursor : cursor + PACKET_STRUCT.size]
            actual_crc = int.from_bytes(packet_bytes[-4:], "little")
            expected_crc = zlib.crc32(payload) & 0xFFFFFFFF
            aligned = actual_crc == expected_crc

        if not aligned:
            idx = buffer.find(PACKET_MAGIC, cursor + 1)
            if idx < 0:
                keep = max(cursor, len(buffer) - (len(PACKET_MAGIC) - 1))
                return packets, buffer[keep:]
            cursor = idx
            continue

        unpacked = PACKET_STRUCT.unpack_from(buffer, cursor)
        packets.append(
            {
                "capture_t_us": unpacked[1],
                "icm_t_us": unpacked[2],
                "icm_gx": unpacked[3],
                "icm_gy": unpacked[4],
                "icm_gz": unpacked[5],
                "icm_ax": unpacked[6],
                "icm_ay": unpacked[7],
                "icm_az": unpacked[8],
                "im948_t_us": unpacked[9],
                "im948_qw": unpacked[10],
                "im948_qx": unpacked[11],
                "im948_qy": unpacked[12],
                "im948_qz": unpacked[13],
                "overrun": unpacked[14],
            }
        )
        cursor += PACKET_STRUCT.size


def packet_to_values(packet: dict[str, object]) -> list[float]:
    return [
        float(packet["capture_t_us"]),
        float(packet["icm_t_us"]),
        float(packet["icm_gx"]),
        float(packet["icm_gy"]),
        float(packet["icm_gz"]),
        float(packet["icm_ax"]),
        float(packet["icm_ay"]),
        float(packet["icm_az"]),
        float(packet["im948_t_us"]),
        float(packet["im948_qw"]),
        float(packet["im948_qx"]),
        float(packet["im948_qy"]),
        float(packet["im948_qz"]),
        float(packet["overrun"]),
    ]


def capture_benchmark_rows(
    port: str, baud: int, duration_seconds: float, settle_seconds: float
) -> tuple[list[dict[str, object]], int]:
    if serial is None:
        raise RuntimeError(
            "pyserial is required. Run with ./scripts/with-idf.sh python or install pyserial."
        )

    rows: list[dict[str, object]] = []
    pending = b""
    started = False
    deadline = 0.0

    with serial.Serial(port, baudrate=baud, timeout=0.02) as ser:  # type: ignore[attr-defined]
        ser.reset_input_buffer()

        settle_deadline = time.monotonic() + settle_seconds
        while time.monotonic() < settle_deadline:
            ser.read(4096)

        ser.reset_input_buffer()

        while True:
            if started and time.monotonic() >= deadline:
                break

            data = ser.read(4096)
            if not data:
                continue

            packets, pending = extract_benchmark_packets_from_chunks([data], pending=pending)
            for packet in packets:
                if not started:
                    started = True
                    deadline = time.monotonic() + duration_seconds
                now = dt.datetime.now().astimezone()
                rows.append(
                    {
                        "host_time_iso": now.isoformat(timespec="microseconds"),
                        "host_time_us": time.time_ns() // 1000,
                        "values": packet_to_values(packet),
                    }
                )

    if not rows:
        raise RuntimeError("No benchmark packets were captured from the serial port.")

    return rows, EXPECTED_COLUMN_COUNT


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Record binary ICM42688 + IM948 benchmark data to CSV.")
    parser.add_argument("--port", default="/dev/cu.usbmodem1301")
    parser.add_argument("--baud", type=int, default=921600)
    parser.add_argument("--seconds", type=float, default=30.0)
    parser.add_argument("--settle-seconds", type=float, default=DEFAULT_SETTLE_SECONDS)
    parser.add_argument("--scene", default="session")
    parser.add_argument("--output", type=pathlib.Path)
    parser.add_argument("--output-dir", type=pathlib.Path, default=pathlib.Path("captures"))
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    output_path = args.output or default_benchmark_output_path(args.output_dir, args.scene)

    try:
        rows, column_count = capture_benchmark_rows(
            args.port, args.baud, args.seconds, args.settle_seconds
        )
        write_rows_to_csv(output_path, rows, column_count)
    except Exception as exc:
        print(f"benchmark capture failed: {exc}", file=sys.stderr)
        return 1

    print(f"captured {len(rows)} rows -> {output_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
