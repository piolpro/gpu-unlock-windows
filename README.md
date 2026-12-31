![gpu-unlock-windows — experimental UEFI research for Windows](assets/banner.svg)

# GPU Unlock for Windows

[![Version](https://img.shields.io/badge/version-2.0.0-76b900)](VERSION) ![Platform](https://img.shields.io/badge/platform-Windows%20x64%20%2F%20UEFI-0078d4) [![License](https://img.shields.io/badge/license-GPL--2.0-blue)](LICENSE) [![Stars](https://img.shields.io/github/stars/piolpro/gpu-unlock-windows?style=flat)](https://github.com/piolpro/gpu-unlock-windows/stargazers)

**A Windows-first research port for investigating GeForce tensor-core throughput before the NVIDIA driver starts.** The UEFI application adapts the upstream initialization research to an x64 Windows boot workflow. It includes a reproducible build recipe, an opt-in target list, boot reporting, and a CUDA benchmark for checking the result on your own machine.

> [!WARNING]
> **Experimental and unsigned.** The maintainer reports a successful local Windows run; device details and reproducible benchmark evidence have not yet been published. A build or a boot report alone does not establish a performance improvement. No speedup is guaranteed. Do not use this on a production or irreplaceable machine.

## At a glance

| Component | Purpose |
| --- | --- |
| Windows UEFI application | Attempts the upstream GPU initialization path before Windows takes control |
| Target selection | Starts with no GPUs selected; user explicitly opts in |
| USB build | Generates the EFI image and local firmware assets from pinned inputs |
| Windows boot handoff | Searches accessible UEFI filesystems for the original Windows boot manager |
| Benchmark helper | Compares like-for-like CUDA matrix-multiplication measurements |

The project aims to leave the installed NVIDIA Windows driver and VBIOS unchanged. Any initialization change is temporary and may be lost when a GPU resets or powers down. The Windows implementation is in [`windows/uefi/`](windows/uefi/README.md).

## Compatibility

These are the architectures covered by the inherited device recipes; they are **not a list of cards confirmed working on Windows**.

| GeForce generation | Examples | Windows status |
| --- | --- | --- |
| Turing / RTX 20 | RTX 2060, 2080 Ti | Experimental |
| Ampere / RTX 30 | RTX 3060, 3080, 3090 Ti | Experimental |
| Ada / RTX 40 | RTX 4060, 4080, 4090 | Experimental |
| Blackwell / RTX 50 | RTX 5060, 5070, 5090 | Not supported |

Check the exact device IDs in [`kernel/gpu_unlock/recipes.c`](kernel/gpu_unlock/recipes.c). Architecture membership alone is not sufficient. Hybrid laptop GPU behavior can also differ from desktop systems.

Use the new, read-only `python tools\gpu_compat.py --scan` or `--id` inventory check before attempting a boot. It reports whether an exact PCI ID has a recipe; see the [compatibility guide](docs/COMPATIBILITY.md) and [RTX 20/30/40 coverage inventory](docs/RTX_COVERAGE.md).

## Build locally

On Windows x64, install Python 3, LLVM (`clang` and `lld-link`), `zstd`, and PowerShell. From the repository root:

```powershell
git clone https://github.com/piolpro/gpu-unlock-windows
cd gpu-unlock-windows
powershell -File windows\uefi\build.ps1
```

The build checks pinned inputs, extracts the required firmware locally, and validates the EFI image format. Output in `windows/uefi/build/`:

- `gpu-unlock.efi` — application
- `gpu-unlock-uefi-usb.zip` — local USB layout
- `usb/` — unpacked layout
- `build-manifest.json` — build details

Generated NVIDIA firmware is not part of this source repository. Review [`firmware/NOTICE.md`](firmware/NOTICE.md) before distributing any extracted files.

## Prepare a controlled test

Read the detailed [UEFI guide](windows/uefi/README.md) and [troubleshooting guide](docs/TROUBLESHOOTING.md) first. Keep a working Windows boot entry, recovery media and your BitLocker recovery key available. The unsigned image will not be accepted by a typical Secure Boot configuration. **Do not weaken the boot policy of a machine you depend on.**

Use a separate FAT32 USB drive for the first manual test. Building or copying the package does not select a GPU by default. The expected layout is:

```text
EFI/BOOT/BOOTX64.EFI
GPU-UNLOCK/TARGETS.TXT
GPU-UNLOCK/610.43.03/...
```

For research on a supported test machine, the [UEFI guide](windows/uefi/README.md) explains target selection and boot behavior. Do not replace Microsoft's boot files. A separate, optional ESP installer is documented there, but automatic boot configuration is not recommended until the manual path has been validated.

After a run, inspect `GPU-UNLOCK/REPORT.TXT` on the application volume. If the application halts because firmware is still active, power off and return to normal Windows boot.

## Measure first; compare second

Start with a known-good baseline before any experimental boot. After an attempted unlock, repeat using the same physical GPU, GPU driver, Python/CUDA/PyTorch versions, power limit and thermal conditions.

```powershell
python tools\tensor_bench.py run --dtype fp16 --output before.json
# After the experimental boot, repeat with identical benchmark settings.
python tools\tensor_bench.py run --dtype fp16 --output after.json
python tools\tensor_bench.py compare before.json after.json
```

The comparison rejects invalid measurements and incompatible benchmark settings. Use `--json` for a machine-readable result. See the [measurement guide](docs/VERIFYING.md) for what the result can and cannot prove. GPU name and software metadata do not prove physical device identity or identical thermal and power conditions.

The research targets FP16/BF16/TF32 matrix math; it is not intended as a gaming, VRAM, memory bandwidth, or quantized INT4/INT8 performance upgrade. [Upstream results](https://github.com/Zagitta/gpu-unlock/discussions/238) describe the original project's results, not measurements of this Windows port.

## Status and feedback

- **Source and build:** available here; CI can validate a build when its runner is available.
- **Windows hardware verification:** the maintainer reports a successful local run. Exact GPU, driver and before/after benchmark data remain unpublished; broad compatibility is not established.
- **Reports:** see [Windows issues](https://github.com/piolpro/gpu-unlock-windows/issues) and [`CONTRIBUTING.md`](CONTRIBUTING.md) for evidence to share. Redact private identifiers and never share recovery keys.
- **Security:** use the private process in [`SECURITY.md`](SECURITY.md).

## Origins and license

The Windows adaptation is maintained in [`piolpro/gpu-unlock-windows`](https://github.com/piolpro/gpu-unlock-windows). The original unlock research, Linux kernel module, firmware extraction and packaging originate from [Zagitta/gpu-unlock](https://github.com/Zagitta/gpu-unlock) and its contributors; their work and history remain credited. The upstream project does not maintain this Windows port. The inherited Linux module and packaging are kept for provenance and are not the Windows installer. See the [firmware provenance notes](firmware/NOTICE.md) for additional research and third-party credits.

Project source is [GPL-2.0-only](LICENSE). Original copyright and license notices are preserved under [`licenses/`](licenses/). NVIDIA firmware remains subject to its own terms. This repository does not claim endorsement by NVIDIA or Microsoft.
