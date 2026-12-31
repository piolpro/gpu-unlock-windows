# SPDX-License-Identifier: GPL-2.0-only
import json
import subprocess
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


    def report(self, **overrides):
        data = {"dtype": "fp16", "size": 8192, "iterations": 30,
                "gpu": "RTX 4090", "tflops": 50.0}
        data.update(overrides)
        return data

    def test_compare_rejects_different_gpu_and_settings(self):
        before = self.report(warmup=5, torch="2.9", cuda="13.0", python="3.13", cuda_capability="8.9")
        for field, value in [("gpu", "RTX 3090"), ("warmup", 10), ("torch", "2.10"),
                             ("cuda", "12.8"), ("python", "3.12"), ("cuda_capability", "8.6")]:
            with self.subTest(field=field), self.assertRaises(SystemExit):
                tensor_bench.compare_reports(before, {**before, field: value})

    def test_compare_rejects_invalid_report_values(self):
        for field, value in [("tflops", 0), ("tflops", -1), ("tflops", float("nan")),
                             ("tflops", float("inf")), ("tflops", True), ("tflops", "50"),
                             ("tflops", 10**400), ("seconds", 0), ("size", True),
                             ("iterations", 0), ("warmup", -1), ("dtype", "int4"), ("gpu", " ")]:
            with self.subTest(field=field, value=value), self.assertRaises(SystemExit):
                tensor_bench.compare_reports(self.report(), self.report(**{field: value}))

    def test_compare_rejects_overflow(self):
        with self.assertRaisesRegex(SystemExit, "not finite"):
            tensor_bench.compare_reports(self.report(tflops=1e-300), self.report(tflops=1e300))

    def test_compare_legacy_optional_metadata(self):
        result = tensor_bench.compare_reports(self.report(), self.report(tflops=75, warmup=5, torch="2.9"))
        self.assertAlmostEqual(result["ratio"], 1.5)

    def test_load_report_windows_bom(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "report.json"
            path.write_text(json.dumps(self.report()), encoding="utf-8-sig")
            self.assertEqual(tensor_bench.load_report(str(path)), self.report())

    def test_load_report_rejects_bad_json_and_missing_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "report.json"
            for contents in ["null", "[]", "{broken"]:
                path.write_text(contents, encoding="utf-8")
                with self.subTest(contents=contents), self.assertRaises(SystemExit):
                    tensor_bench.load_report(str(path))
            with self.assertRaises(SystemExit):
                tensor_bench.load_report(str(path.with_name("nonexistent.json")))

    def test_cli_json_and_malformed_report(self):
        with tempfile.TemporaryDirectory() as tmp:
            before, after = Path(tmp) / "before.json", Path(tmp) / "after.json"
            before.write_text(json.dumps(self.report()), encoding="utf-8")
            after.write_text(json.dumps(self.report(tflops=75)), encoding="utf-8")
            command = [sys.executable, tensor_bench.__file__, "compare", str(before), str(after), "--json"]
            result = subprocess.run(command, capture_output=True, text=True, check=True)
            self.assertEqual(json.loads(result.stdout)["speedup_percent"], 50.0)
            after.write_text("null", encoding="utf-8")
            result = subprocess.run(command, capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("expected a JSON object", result.stderr)
            self.assertNotIn("Traceback", result.stderr)

    def test_cli_rejects_negative_warmup_without_cuda(self):
        result = subprocess.run([sys.executable, tensor_bench.__file__, "run", "--warmup", "-1"],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 2)
        self.assertIn("--warmup must be non-negative", result.stderr)


if __name__ == "__main__":
    unittest.main()
