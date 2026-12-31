# Windows UEFI port

Experimental UEFI pre-boot application that runs the same unlock core as the Linux kernel module before the Windows NVIDIA driver initializes a supported GPU.

## Status

The build script includes PE/UEFI image-format checks. The maintainer reports a successful local Windows run; device details and independent benchmark evidence remain unpublished. Treat it as experimental and keep a known-good boot path available.

Supported GPUs are the Turing, Ampere, and Ada Lovelace cards listed in [`../../kernel/gpu_unlock/recipes.c`](../../kernel/gpu_unlock/recipes.c). Blackwell is not supported.

## Build

Requirements on Windows:

- Python 3
- LLVM (`clang` and `lld-link`)
- zstd
- PowerShell

Build from the repository root:

```powershell
powershell -ExecutionPolicy Bypass -File windows\uefi\build.ps1
```

The build downloads the pinned NVIDIA inputs, extracts the required firmware, verifies the EFI image, and creates:

- `windows\uefi\build\gpu-unlock.efi`
- `windows\uefi\build\gpu-unlock-uefi-usb.zip`
- `windows\uefi\build\usb\` — the unzipped USB tree

The generated firmware is not committed. NVIDIA firmware remains under its own license; see `firmware/NOTICE.md` and the generated `NVIDIA-LICENSE`.

## USB boot use

1. Format a USB stick as FAT32.
2. Extract `gpu-unlock-uefi-usb.zip` to the root of the USB stick.
3. Edit `\GPU-UNLOCK\TARGETS.TXT` on the USB stick. Replace the placeholder with `all`, or add one PCI address per line such as `0000:01:00.0`.
4. Disable Secure Boot, or sign/enroll `EFI\BOOT\BOOTX64.EFI` yourself. The built image is unsigned.
5. Boot the USB stick. After an attempt, when safe to continue, the application searches accessible UEFI filesystems and tries to chain-load `\EFI\Microsoft\Boot\bootmgfw.efi` and continue into Windows.
6. Check `\GPU-UNLOCK\REPORT.TXT` on the USB stick for the unlock log.

## Use without USB

`install-esp.ps1` can copy the build to the machine's EFI System Partition and create a separate UEFI boot entry. It does not overwrite the Windows boot files. Run it from an elevated administrator PowerShell after building:

```powershell
powershell -ExecutionPolicy Bypass -File windows\uefi\install-esp.ps1
```

The default boot order keeps Windows first so the `gpu-unlock UEFI` entry can be tested manually from the firmware boot menu. For automatic unlocking before every Windows boot, pass `-BootFirst`:

```powershell
powershell -ExecutionPolicy Bypass -File windows\uefi\install-esp.ps1 -BootFirst
```

Use `-Uninstall` to remove the files and boot entry. The installer exports a BCD backup under `build\esp-backups`, preserves an existing `TARGETS.TXT`, and checks free space before copying.

The payload currently needs about 115 MiB free. Many Windows EFI System Partitions are only 100 MiB total; use USB there unless the machine has a larger FAT32 EFI partition. Have installation media and the BitLocker recovery key available before changing Secure Boot or boot entries.

The application expects the `GPU-UNLOCK` directory on the same filesystem as the EFI application.

## Warnings

- Run the application only before Windows loads the NVIDIA driver. It cannot unlock a GPU after the driver has initialized it.
- Changing Secure Boot or boot configuration can trigger BitLocker recovery.
- Do not overwrite the existing Windows boot files. Keep the original `bootmgfw.efi` unchanged so the chain-load step and normal Windows boot remain available.
- Laptops that fully power off the discrete GPU can lose the unlock when the GPU powers down.
- If firmware does not stop, the application intentionally halts instead of booting with live DMA state. Power off before trying again.

## Files

- `app.c` — device selection, firmware preparation, unlock orchestration, report status, and Windows chain-load
- `compat.c` / `compat.h` — Linux kernel API compatibility layer over UEFI services
- `platform.c` / `platform.h` — UEFI filesystem, logging, allocation, timing, and target parsing
- `uefi.h` — minimal UEFI ABI definitions used by this port
- `build.ps1` — firmware extraction, compilation, EFI validation, and USB packaging
- `install-esp.ps1` — optional EFI System Partition installer and removal helper
