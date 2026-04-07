#!/usr/bin/env python3

import importlib.util
import pathlib
import struct
import sys
import unittest
import zlib


ROOT_DIR = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_PATH = ROOT_DIR / "scripts" / "record_im948_benchmark.py"


def load_script_module():
    sys.path.insert(0, str(ROOT_DIR / "scripts"))
    spec = importlib.util.spec_from_file_location("record_im948_benchmark", SCRIPT_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"unable to load script module from {SCRIPT_PATH}")

    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class RecordIm948BenchmarkTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = load_script_module()

    def _pack_packet(self, capture_t_us: int, icm_t_us: int, im948_t_us: int, overrun: int) -> bytes:
        payload = struct.pack(
            "<4sQQffffffQffffI",
            b"BMK1",
            capture_t_us,
            icm_t_us,
            1.0,
            2.0,
            3.0,
            4.0,
            5.0,
            6.0,
            im948_t_us,
            0.1,
            0.2,
            0.3,
            0.4,
            overrun,
        )
        crc = zlib.crc32(payload) & 0xFFFFFFFF
        return payload + struct.pack("<I", crc)

    def test_extract_benchmark_packets_from_chunks_skips_noise_and_handles_split_packets(self):
        packet_a = self._pack_packet(1000, 900, 800, 0)
        packet_b = self._pack_packet(3000, 2900, 2800, 1)
        chunks = [
            b"boot log\n",
            packet_a[:17],
            packet_a[17:] + packet_b[:23],
            packet_b[23:] + b"tail",
        ]

        packets, pending = self.module.extract_benchmark_packets_from_chunks(chunks)

        self.assertEqual(len(packets), 2)
        self.assertEqual(packets[0]["capture_t_us"], 1000)
        self.assertEqual(packets[0]["icm_t_us"], 900)
        self.assertEqual(packets[0]["im948_t_us"], 800)
        self.assertEqual(packets[0]["overrun"], 0)
        self.assertEqual(packets[1]["capture_t_us"], 3000)
        self.assertEqual(packets[1]["overrun"], 1)
        self.assertEqual(pending, b"tail")


if __name__ == "__main__":
    unittest.main()
