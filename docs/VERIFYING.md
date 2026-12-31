# Verifying the Windows unlock

The maintainer reports a successful Windows run, but reproducible baseline and after-run measurements have not yet been published. Use controlled, repeated measurements rather than estimating performance from clocks, game frame rates, INT8/FP8 inference, or decode speed.

## 1. Install a CUDA build of PyTorch

Install the current CUDA build using the selector at <https://pytorch.org/get-started/locally/>, then confirm CUDA is visible:

```powershell
python -c "import torch; print(torch.cuda.is_available(), torch.cuda.get_device_name(0))"
```

## 2. Capture the locked baseline

Before booting the UEFI application, create the output folder with `New-Item -ItemType Directory -Force benchmarks`, then run:

```powershell
python tools\tensor_bench.py run --dtype fp16 --output benchmarks\locked-fp16.json
python tools\tensor_bench.py run --dtype bf16 --output benchmarks\locked-bf16.json
```

Use the same GPU, driver, power limit, Python environment, matrix size, and iteration count for both runs.

## 3. Boot the unlock and capture the unlocked result

Boot the USB stick or `gpu-unlock UEFI` boot entry, allow it to chain-load Windows, then repeat:

```powershell
python tools\tensor_bench.py run --dtype fp16 --output benchmarks\unlocked-fp16.json
python tools\tensor_bench.py run --dtype bf16 --output benchmarks\unlocked-bf16.json
```

## 4. Compare the reports

```powershell
python tools\tensor_bench.py compare benchmarks\locked-fp16.json benchmarks\unlocked-fp16.json
python tools\tensor_bench.py compare benchmarks\locked-bf16.json benchmarks\unlocked-bf16.json
```

The comparison rejects malformed reports, nonpositive or nonfinite measurements, and differences in GPU name, dtype, size, iteration count, or mutually recorded software versions and warmup. Older reports without optional metadata still load; they cannot establish that missing settings match. Neither a successful comparison nor a GPU name proves that the same physical GPU, driver, power limit and thermal conditions were used. Run repeated trials and report raw values, not just the fastest result. Matrix multiplication measures only that workload; it cannot establish a speedup for unrelated tasks.

## 5. Report a failure with evidence

If there is no improvement, include in the report:

- GPU model and PCI ID
- NVIDIA driver version and Windows build
- `GPU-UNLOCK\REPORT.TXT` from the USB stick or EFI partition
- both locked and unlocked JSON reports
- whether Secure Boot, BitLocker, Resizable BAR, or a laptop hybrid-graphics mode is in use

Report Windows-specific evidence in this repository, with private data redacted. Keep upstream results separate from the Windows port.
