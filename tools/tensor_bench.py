#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Measure and compare CUDA tensor-core matrix throughput before/after unlocking."""

from __future__ import annotations

import argparse
import json
import platform
import sys
import time
from pathlib import Path

DTYPES = ("fp16", "bf16", "tf32", "fp32")


def matmul_flops(size: int, iterations: int) -> int:
    return 2 * size * size * size * iterations


def tflops(size: int, iterations: int, seconds: float) -> float:
    if seconds <= 0:
        return 0.0
    return matmul_flops(size, iterations) / seconds / 1e12


def _import_torch():
    try:
        import torch  # type: ignore
    except ImportError as exc:
        raise SystemExit(
            "PyTorch with CUDA support is required for 'run'. "
            "Install a CUDA build from https://pytorch.org/get-started/locally/."
        ) from exc
    return torch


def run_benchmark(args: argparse.Namespace) -> dict:
    torch = _import_torch()
    if not torch.cuda.is_available():
        raise SystemExit("CUDA is not available to PyTorch on this machine")

    device = torch.device("cuda")
    dtype_name = args.dtype
    if dtype_name == "fp16":
        dtype = torch.float16
    elif dtype_name == "bf16":
        dtype = torch.bfloat16
    else:
        dtype = torch.float32

    torch.backends.cuda.matmul.allow_tf32 = dtype_name == "tf32"
    torch.manual_seed(0)

    a = torch.randn((args.size, args.size), device=device, dtype=dtype)
    b = torch.randn((args.size, args.size), device=device, dtype=dtype)

    for _ in range(args.warmup):
        torch.matmul(a, b)
    torch.cuda.synchronize()

    start = torch.cuda.Event(enable_timing=True)
    end = torch.cuda.Event(enable_timing=True)
    start.record()
    for _ in range(args.iterations):
        torch.matmul(a, b)
    end.record()
    torch.cuda.synchronize()

    seconds = start.elapsed_time(end) / 1000.0
    result = {
        "schema": 1,
        "created_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "dtype": dtype_name,
        "size": args.size,
        "iterations": args.iterations,
        "seconds": seconds,
        "tflops": tflops(args.size, args.iterations, seconds),
        "gpu": torch.cuda.get_device_name(0),
        "cuda_capability": ".".join(str(x) for x in torch.cuda.get_device_capability(0)),
        "torch": torch.__version__,
        "cuda": torch.version.cuda,
        "python": platform.python_version(),
    }
    if args.output:
        Path(args.output).write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result, indent=2))
    return result


def load_report(path: str) -> dict:
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    required = {"dtype", "size", "iterations", "tflops", "gpu"}
    missing = sorted(required - set(data))
    if missing:
        raise SystemExit(f"{path}: missing fields: {', '.join(missing)}")
    return data


def compare_reports(before: dict, after: dict) -> dict:
    if before["dtype"] != after["dtype"]:
        raise SystemExit("reports use different dtypes")
    if before["size"] != after["size"] or before["iterations"] != after["iterations"]:
        raise SystemExit("reports use different benchmark shapes or iteration counts")
    old = float(before["tflops"])
    new = float(after["tflops"])
    ratio = new / old if old else 0.0
    return {
        "dtype": before["dtype"],
        "gpu_before": before.get("gpu", "unknown"),
        "gpu_after": after.get("gpu", "unknown"),
        "before_tflops": old,
        "after_tflops": new,
        "ratio": ratio,
        "speedup_percent": (ratio - 1.0) * 100.0,
    }


def print_comparison(comparison: dict) -> None:
    print(f"dtype: {comparison['dtype']}")
    print(f"before: {comparison['before_tflops']:.2f} TFLOP/s ({comparison['gpu_before']})")
    print(f"after:  {comparison['after_tflops']:.2f} TFLOP/s ({comparison['gpu_after']})")
    print(f"change: {comparison['ratio']:.2f}x ({comparison['speedup_percent']:+.1f}%)")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)

    run = sub.add_parser("run", help="run a CUDA matmul benchmark")
    run.add_argument("--dtype", choices=DTYPES, default="fp16")
    run.add_argument("--size", type=int, default=8192)
    run.add_argument("--iterations", type=int, default=30)
    run.add_argument("--warmup", type=int, default=5)
    run.add_argument("--output", help="write the report JSON to this path")

    compare = sub.add_parser("compare", help="compare before/after report JSON files")
    compare.add_argument("before")
    compare.add_argument("after")
    compare.add_argument("--json", action="store_true", help="print machine-readable JSON")
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if args.command == "run":
        if args.size < 512:
            parser.error("--size must be at least 512")
        if args.iterations < 1:
            parser.error("--iterations must be positive")
        run_benchmark(args)
        return 0

    comparison = compare_reports(load_report(args.before), load_report(args.after))
    if args.json:
        print(json.dumps(comparison, indent=2))
    else:
        print_comparison(comparison)
    return 0


if __name__ == "__main__":
    sys.exit(main())
