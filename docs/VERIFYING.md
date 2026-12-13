# Verifying the Windows unlock

Use a controlled before/after benchmark. Do not judge the unlock by `nvidia-smi` clock speeds, game frame rates, INT8/FP8 inference, or token-generation decode speed; those paths are not the FP16/BF16/TF32 tensor-core cap this project removes.

## 1. Install a CUDA build of PyTorch

Install the current CUDA build using the selector at <https://pytorch.org/get-started/locally/>, then confirm CUDA is visible:

```powershell
python -c "import torch; print(torch.cuda.is_available(), torch.cuda.get_device_name(0))"
```

## 2. Capture the locked baseline

Before booting the UEFI application, run:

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

For compute-bound matmul on a supported GPU, the tensor-core rate should move toward approximately 2x. Real workloads normally improve less because memory bandwidth, power limits, kernel launch overhead, and non-matmul work remain unchanged.

## 5. Report a failure with evidence

If there is no improvement, include in the report:

- GPU model and PCI ID
- NVIDIA driver version and Windows build
- `GPU-UNLOCK\REPORT.TXT` from the USB stick or EFI partition
- both locked and unlocked JSON reports
- whether Secure Boot, BitLocker, Resizable BAR, or a laptop hybrid-graphics mode is in use

Follow the issue template instead of reporting a successful result as an issue. Successful benchmark numbers belong in the upstream success discussion linked from the README.
