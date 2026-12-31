# SPDX-License-Identifier: GPL-2.0-only
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import gpu_compat


class GpuCompatTests(unittest.TestCase):
    def test_existing_table(self):
        table = gpu_compat.load_recipe_table()
        self.assertGreater(len(table), 0)
        self.assertEqual(table["2684"], "AD102")
        self.assertEqual(table["2204"], "GA102")
        self.assertEqual(table["1E04"], "TU102")

    def test_device_input_forms(self):
        for sample in ["2684", "0x2684", "10DE:2684", "0x268410de",
                       r"PCI\VEN_10DE&DEV_2684&SUBSYS_12345678&REV_A1"]:
            with self.subTest(sample=sample):
                self.assertEqual(gpu_compat.parse_device_id(sample), "2684")

    def test_reject_other_vendors_and_invalid_input(self):
        for sample in ["8086:2684", "0x26848086", r"PCI\VEN_1002&DEV_2684", "not-a-pci-id"]:
            with self.subTest(sample=sample), self.assertRaises(ValueError):
                gpu_compat.parse_device_id(sample)

    def test_unknown_device_stays_unlisted(self):
        self.assertEqual(gpu_compat.classify("FFFF", gpu_compat.load_recipe_table()),
                         {"device_id": "10de:ffff", "recipe_listed": False, "recipe_family": None})

    def test_scan_only_reads_inventory(self):
        result = subprocess.CompletedProcess(args=[], returncode=0,
            stdout='NVIDIA GeForce RTX 4090, 0x268410DE, 00000000:01:00.0, 610.43\n'
                   'NVIDIA Unknown, 0xFFFF10DE, 00000000:02:00.0, 610.43\n')
        with patch.object(gpu_compat.subprocess, "run", return_value=result) as invocation:
            rows = gpu_compat.scan_inventory(gpu_compat.load_recipe_table())
        self.assertEqual([row["recipe_listed"] for row in rows], [True, False])
        self.assertIn("--query-gpu=name,pci.device_id,pci.bus_id,driver_version", invocation.call_args.args[0])
        self.assertTrue(invocation.call_args.kwargs["check"])

    def test_inventory_rejects_bad_csv(self):
        with self.assertRaises(ValueError):
            gpu_compat.parse_inventory("NVIDIA, 0x268410DE", {})
        with self.assertRaises(ValueError):
            gpu_compat.parse_inventory("", {})

    def test_bad_recipe_table_rejected(self):
        with tempfile.TemporaryDirectory() as work:
            path = Path(work) / "recipes.c"
            path.write_text("static const struct gu_card cards[] = {GA102(0x2204), GA102(0x2204)};", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "duplicate"):
                gpu_compat.load_recipe_table(path)

    def test_cli_mixed_ids(self):
        call = subprocess.run([sys.executable, gpu_compat.__file__, "--id", "2684", "--id", "FFFF", "--json"],
                              capture_output=True, text=True)
        self.assertEqual(call.returncode, 1)
        data = json.loads(call.stdout)
        self.assertEqual([row["recipe_listed"] for row in data["devices"]], [True, False])
        self.assertIn("not proof", data["note"])
        self.assertFalse(call.stderr)

    def test_cli_invalid(self):
        call = subprocess.run([sys.executable, gpu_compat.__file__, "--id", "garbage"], capture_output=True, text=True)
        self.assertEqual(call.returncode, 2)
        self.assertIn("invalid PCI ID", call.stderr)
        self.assertNotIn("Traceback", call.stderr)


if __name__ == "__main__":
    unittest.main()
