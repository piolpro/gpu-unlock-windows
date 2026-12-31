#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Read-only GPU inventory and current recipe-table compatibility check."""

from __future__ import annotations

import argparse
import csv
import json
from pathlib import Path
import re
import subprocess
import sys

RECIPE_SOURCE = Path(__file__).resolve().parents[1] / "kernel" / "gpu_unlock" / "recipes.c"


def load_recipe_table(path: Path = RECIPE_SOURCE) -> dict[str, str]:
    source = re.sub(r"/\*.*?\*/|//[^\n]*", "", path.read_text(encoding="utf-8"), flags=re.S)
    match = re.search(r"static\s+const\s+struct\s+gu_card\s+cards\[\]\s*=\s*\{(.*?)\};", source, re.S)
    if not match:
        raise ValueError("could not find the existing device table")
    table: dict[str, str] = {}
    for item in match.group(1).split(","):
        if not item.strip():
            continue
        entry = re.fullmatch(r"\s*([A-Z]+\d+)\s*\(\s*0x([0-9a-fA-F]{4})\s*\)\s*", item)
        if not entry:
            raise ValueError("unexpected device table entry; refresh the inventory parser")
        family, device = entry.groups()
        device = device.upper()
        if device in table:
            raise ValueError(f"duplicate device ID {device}")
        table[device] = family
    if not table:
        raise ValueError("empty device table")
    return table


def parse_device_id(raw: str) -> str:
    value = raw.strip().upper()
    if match := re.fullmatch(r"(?:0X)?([0-9A-F]{4})", value):
        return match.group(1)
    if match := re.fullmatch(r"([0-9A-F]{4}):([0-9A-F]{4})", value):
        vendor, device = match.groups()
    elif match := re.fullmatch(r"0X([0-9A-F]{4})([0-9A-F]{4})", value):
        device, vendor = match.groups()  # NVIDIA-SMI packed PCI device/vendor ID
    elif match := re.fullmatch(r"PCI\\VEN_([0-9A-F]{4})&DEV_([0-9A-F]{4})(?:&[A-Z0-9_]+)*", value):
        vendor, device = match.groups()
    else:
        raise ValueError(f"invalid PCI ID: {raw!r}")
    if vendor != "10DE":
        raise ValueError(f"not an NVIDIA PCI vendor ID: {vendor}")
    return device


def classify(raw: str, table: dict[str, str], **metadata: str) -> dict:
    device = parse_device_id(raw)
    family = table.get(device)
    return {"device_id": f"10de:{device.lower()}", "recipe_listed": family is not None,
            "recipe_family": family, **metadata}


def parse_inventory(output: str, table: dict[str, str]) -> list[dict]:
    results = []
    for row in csv.reader(output.splitlines(), skipinitialspace=True):
        if not row or all(not field.strip() for field in row):
            continue
        if len(row) != 4:
            raise ValueError("unexpected NVIDIA-SMI CSV result; expected name, device ID, bus ID, driver")
        name, raw_id, bus, driver = (cell.strip() for cell in row)
        if not all((name, raw_id, bus, driver)):
            raise ValueError("incomplete NVIDIA-SMI GPU record")
        results.append(classify(raw_id, table, name=name, bus_id=bus, driver_version=driver))
    if not results:
        raise ValueError("no NVIDIA GPU records returned")
    return results


def scan_inventory(table: dict[str, str]) -> list[dict]:
    # Standard NVIDIA read-only inventory. Never run the EFI application or change settings.
    output = subprocess.run(
        ["nvidia-smi", "--query-gpu=name,pci.device_id,pci.bus_id,driver_version", "--format=csv,noheader,nounits"],
        check=True, capture_output=True, text=True, timeout=15,
    )
    return parse_inventory(output.stdout, table)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--id", action="append", help="NVIDIA device ID or Windows hardware ID; repeat for multiple devices")
    source.add_argument("--scan", action="store_true", help="read GPU inventory with NVIDIA-SMI")
    source.add_argument("--list", action="store_true", help="list the IDs already present in this checkout's recipe table")
    parser.add_argument("--json", action="store_true", help="output JSON")
    args = parser.parse_args(argv)
    try:
        table = load_recipe_table()
        if args.scan:
            results = scan_inventory(table)
        elif args.list:
            results = [classify(device, table) for device in sorted(table)]
        else:
            results = [classify(device, table) for device in args.id]
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        print(f"gpu_compat: {exc}", file=sys.stderr)
        if args.scan:
            print("Use Device Manager and --id if NVIDIA-SMI is unavailable.", file=sys.stderr)
        return 2

    note = "Recipe-table membership is not proof of a successful Windows unlock. No hardware settings changed."
    if args.json:
        print(json.dumps({"recipe_count": len(table), "devices": results, "note": note}, indent=2))
    else:
        print(f"{len(table)} device IDs currently listed in the recipe table.")
        for entry in results:
            label = entry["recipe_family"] or "not listed"
            name = f" ({entry['name']})" if "name" in entry else ""
            print(f"{entry['device_id']}{name}: {label}")
        print(note)
    return 0 if all(device["recipe_listed"] for device in results) else 1


if __name__ == "__main__":
    sys.exit(main())
