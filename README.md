![gpu-unlock: full-speed tensor cores for GeForce RTX](assets/banner.svg)

# gpu-unlock-windows

### Boot once before Windows. Run supported GeForce tensor cores at full speed.

`gpu-unlock-windows` is an experimental UEFI pre-boot unlocker for NVIDIA GeForce RTX 20, 30, and 40 series GPUs. It removes the FP16/BF16/TF32 tensor-core throughput cap before the stock Windows NVIDIA driver loads — no patched driver, no VBIOS flash, and no persistent userspace patch.

![Version](https://img.shields.io/badge/version-2.0.0-76b900)![RTX 20 | 30 | 40](https://img.shields.io/badge/GeForce-RTX%2020%20%7C%2030%20%7C%2040-76b900?logo=nvidia&logoColor=white)![Windows UEFI](https://img.shields.io/badge/platform-Windows%20UEFI-informational?logo=windows&logoColor=white)![License GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-blue)![Stars](https://img.shields.io/github/stars/piolpro/gpu-unlock-windows?style=flat&color=yellow)

**Up to 2× FP16 / BF16 / TF32 tensor throughput** · **+25–55% LLM prefill** · **+25–50% fine-tuning** · **+30–55% image generation**

> [!WARNING]
> This port is experimental and has **not yet been validated on real hardware**. The EFI image is unsigned. Read the safety notes below before booting it.

---

## What this is

`gpu-unlock-windows` is a Windows-focused port of [Zagitta/gpu-unlock](https://github.com/Zagitta/gpu-unlock). It runs the same NVIDIA firmware unlock as a UEFI application before Windows loads the stock NVIDIA driver.

NVIDIA ships GeForce cards with FP16, BF16, and TF32 tensor-core math capped to half speed. The same silicon in professional cards runs at full rate. This project removes that cap before the unmodified NVIDIA driver initializes the GPU. It is not a patched Windows driver, not a VBIOS flash, and not a post-boot userspace patch.

The implementation and detailed port documentation live in [`windows/uefi`](windows/uefi/README.md). Use [`docs/VERIFYING.md`](docs/VERIFYING.md) for the controlled before/after benchmark procedure and [`docs/TROUBLESHOOTING.md`](docs/TROUBLESHOOTING.md) when boot or performance validation fails.

## Quick start

### 1. Get the USB image

Build it yourself from this repository, or use the `gpu-unlock-uefi-usb` artifact produced by the GitHub Actions CI workflow when available.

### 2. Prepare a FAT32 USB stick

Extract `gpu-unlock-uefi-usb.zip` to the root of the USB stick. The layout must include:

```text
EFI\BOOT\BOOTX64.EFI
GPU-UNLOCK\TARGETS.TXT
GPU-UNLOCK\610.43.03\...
```

Edit `\GPU-UNLOCK\TARGETS.TXT` and replace the placeholder with either:

```text
all
```

or one PCI address per line, for example:

```text
0000:01:00.0
```

### 3. Boot it before Windows

1. Disable Secure Boot, or sign/enroll `EFI\BOOT\BOOTX64.EFI` yourself.
2. Boot the USB stick.
3. The application unlocks selected supported GPUs and tries to chain-load `\EFI\Microsoft\Boot\bootmgfw.efi` into Windows.
4. Check `\GPU-UNLOCK\REPORT.TXT` for the log.

Changing Secure Boot or boot configuration can trigger BitLocker recovery. Have the recovery key available.

## Why this port is different

| Approach | What it changes | Persistence |
| --- | --- | --- |
| This project | GPU initialization state before the Windows driver loads | Until GPU power/reset loss |
| Patched Windows driver | NVIDIA driver binaries or driver behavior | Breaks on driver updates/signature enforcement |
| VBIOS flash | Persistent GPU boot firmware | Persistent and higher-risk |
| Userspace post-boot patch | Attempts changes after driver initialization | Too late for this unlock path |

The result is designed for local AI workloads that depend on FP16, BF16, or TF32 tensor-core matrix math while keeping the installed NVIDIA driver unmodified.

## Build from source

Requirements on Windows:

- Python 3
- LLVM (`clang` and `lld-link`)
- zstd
- PowerShell

Then run:

```powershell
git clone https://github.com/piolpro/gpu-unlock-windows
cd gpu-unlock-windows
powershell -ExecutionPolicy Bypass -File windows\uefi\build.ps1
```

Outputs:

- `windows\uefi\build\gpu-unlock.efi`
- `windows\uefi\build\gpu-unlock-uefi-usb.zip`
- `windows\uefi\build\usb\`
- `windows\uefi\build\build-manifest.json`

The build downloads pinned NVIDIA inputs and extracts the required firmware locally. Generated firmware is not committed to the repository. NVIDIA firmware remains under its own license.

## Supported GPUs

| Generation | Examples | Status |
| --- | --- | --- |
| **Ampere** (RTX 30) | RTX 3050–3090 Ti, RTX 3070/3080 Laptop GPUs | Experimental in this Windows port |
| **Ada Lovelace** (RTX 40) | RTX 4050–4090 D and supported Laptop GPUs | Experimental in this Windows port |
| **Turing** (RTX 20) | RTX 2060–2080 Ti, Titan RTX | Experimental in this Windows port |
| **Blackwell** (RTX 50) | RTX 50 series | Not supported |

The exact supported PCI device IDs are in [`kernel/gpu_unlock/recipes.c`](kernel/gpu_unlock/recipes.c).

Laptops can lose the unlock when the discrete GPU is fully powered off.

## Use without USB

An optional installer can copy the build to the machine's EFI System Partition and create a separate UEFI boot entry without overwriting the Windows boot files. Run it from an elevated administrator PowerShell after building:

```powershell
powershell -ExecutionPolicy Bypass -File windows\uefi\install-esp.ps1
```

By default Windows remains first in the firmware boot order so you can test the `gpu-unlock UEFI` entry manually from the firmware boot menu. To run the unlock automatically before every Windows boot, use:

```powershell
powershell -ExecutionPolicy Bypass -File windows\uefi\install-esp.ps1 -BootFirst
```

Remove the files and boot entry with:

```powershell
powershell -ExecutionPolicy Bypass -File windows\uefi\install-esp.ps1 -Uninstall
```

The installer exports a BCD backup, preserves an existing `TARGETS.TXT`, and checks free space before copying. The payload currently needs about **115 MiB free**; many Windows EFI System Partitions are only 100 MiB total, so USB remains the practical option there unless you have a larger FAT32 EFI partition. Changing boot entries or Secure Boot can trigger BitLocker recovery.

## Verify the unlock

Use the included CUDA matmul benchmark for controlled before/after evidence:

```powershell
python tools\tensor_bench.py run --dtype fp16 --output locked-fp16.json
# boot through the UEFI unlocker, then:
python tools\tensor_bench.py run --dtype fp16 --output unlocked-fp16.json
python tools\tensor_bench.py compare locked-fp16.json unlocked-fp16.json
```

The full procedure, including BF16 measurements and failure-report requirements, is in [`docs/VERIFYING.md`](docs/VERIFYING.md).

## Expected speedups

The tensor-core rate doubles where the workload is limited by FP16/BF16/TF32 matrix math and the card has enough power headroom. Typical results reported upstream:

| Workload | Typical speedup |
| --- | --- |
| LLM prefill / prompt processing | +25–55% |
| LoRA and full fine-tuning in BF16 | +25–50% |
| Image generation in FP16/BF16 | +30–55% |
| FlashAttention / SDPA kernels | +50–60% |
| LLM decode / token generation | No significant change |
| INT8, FP8, INT4, gaming, FP32 CUDA | No change |

See [upstream benchmark reports](https://github.com/Zagitta/gpu-unlock/discussions/238) for details. Do not open upstream issues for Windows-port problems unless they are reproducible upstream.

## Troubleshooting and support

Start with [`docs/TROUBLESHOOTING.md`](docs/TROUBLESHOOTING.md). Security-sensitive reports should follow [`SECURITY.md`](SECURITY.md); contribution and hardware-reporting expectations are in [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Safety notes

- Run only before Windows loads the NVIDIA driver.
- Do not use it on a GPU already initialized by another driver.
- Keep a known-good Windows boot path available.
- BitLocker recovery may be triggered by Secure Boot or boot-entry changes.
- If GPU firmware does not stop cleanly, the application halts instead of booting with live DMA state; power off before retrying.
- Generated NVIDIA firmware is subject to NVIDIA's license terms; see [`firmware/NOTICE.md`](firmware/NOTICE.md) and [`licenses/`](licenses/).

## Attribution

This repository is based on [Zagitta/gpu-unlock](https://github.com/Zagitta/gpu-unlock). The Windows UEFI compatibility layer and boot flow are implemented in [`windows/uefi`](windows/uefi/README.md), reusing the upstream unlock core in [`kernel/gpu_unlock`](kernel/gpu_unlock/).

Upstream's Linux module, benchmark data, firmware extraction logic, and unlock research remain credited to their original authors. This repository is not the upstream project and upstream does not maintain the Windows port.

## License

GPL-2.0-only for the project code. NVIDIA firmware and extracted firmware assets remain under their own terms.
