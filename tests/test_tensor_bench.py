# SPDX-License-Identifier: GPL-2.0-only
import json
import tempfile
import unittest
from pathlib import Path

import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import tensor_bench


class TensorBenchTests(unittest.TestCase):
    def test_flops_and_tflops(self):
        self.assertEqual(tensor_bench.matmul_flops(1024, 2), 2 * 1024**3 * 2)
        self.assertAlmostEqual(tensor_bench.tflops(1024, 2, 0.001), 2 * 1024**3 * 2 / 0.001 / 1e12)

    def test_compare_reports(self):
        before = {"dtype": "fp16", "size": 8192, "iterations": 30, "tflops": 50.0, "gpu": "RTX 4090"}
        after = {"dtype": "fp16", "size": 8192, "iterations": 30, "tflops": 100.0, "gpu": "RTX 4090"}
        comparison = tensor_bench.compare_reports(before, after)
        self.assertEqual(comparison["ratio"], 2.0)
        self.assertEqual(comparison["speedup_percent"], 100.0)

    def test_load_report_rejects_missing_fields(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "bad.json"
            path.write_text(json.dumps({"dtype": "fp16"}), encoding="utf-8")
            with self.assertRaises(SystemExit):
                tensor_bench.load_report(str(path))

    def test_compare_rejects_mismatched_dtype(self):
        before = {"dtype": "fp16", "size": 8192, "iterations": 30, "tflops": 50.0, "gpu": "RTX 4090"}
        after = {"dtype": "bf16", "size": 8192, "iterations": 30, "tflops": 100.0, "gpu": "RTX 4090"}
        with self.assertRaises(SystemExit):
            tensor_bench.compare_reports(before, after)


if __name__ == "__main__":
    unittest.main()
