# Troubleshooting the Windows UEFI port

## The USB stick does not boot

- Confirm the USB filesystem is FAT32.
- Confirm `EFI\BOOT\BOOTX64.EFI` exists at exactly that path.
- Disable Secure Boot or sign/enroll the EFI image yourself.
- Try the firmware boot menu instead of changing the permanent boot order.
- Rebuild the image; the build validates the PE header, machine type, and EFI subsystem before packaging.

## Windows boots but the report is missing

The application writes `GPU-UNLOCK\REPORT.TXT` on the same filesystem that contains the EFI application. If you installed to the EFI System Partition, mount that partition or inspect it from another operating system. If the report is absent, the application probably did not run.

## `TARGETS.TXT` selects nothing

The packaged file intentionally selects no GPUs until edited. Replace the comment lines with either `all` or one PCI address per line, for example `0000:01:00.0`. Keep the file in `GPU-UNLOCK\TARGETS.TXT` beside the firmware directory.

## Windows does not chain-load

The application looks for `\EFI\Microsoft\Boot\bootmgfw.efi` on the same filesystem. USB boot normally cannot contain the Windows boot manager unless it was copied there, so use the EFI System Partition installer for automatic chain-loading. Do not overwrite or rename the original Windows boot files.

## BitLocker asks for the recovery key

Changing Secure Boot state, firmware boot entries, or boot measurement can invalidate the TPM measurement used by BitLocker. Enter the recovery key, then consider backing up and re-enabling BitLocker after the final boot configuration is known. This is expected Windows behavior, not evidence that the GPU unlock failed.

## A laptop loses the unlock

Many laptops fully power down the discrete GPU in hybrid or battery-saving modes. The unlock is not persistent across GPU power loss. Test with the discrete GPU forced on, or repeat the UEFI unlock before each Windows boot.

## Firmware does not stop cleanly

The application intentionally halts instead of booting while firmware-owned DMA state may still be active. Power the machine off, wait several seconds, and boot normally. Include `GPU-UNLOCK\REPORT.TXT` in a failure report.

## Performance does not change

First verify with the controlled matmul benchmark in [`VERIFYING.md`](VERIFYING.md). The unlock does not affect gaming, FP32 CUDA, INT8, FP8, INT4, memory bandwidth, or autoregressive LLM decode in a significant way.
