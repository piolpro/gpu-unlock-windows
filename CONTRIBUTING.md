# Contributing to the Windows port

Fixes and reproducible reports are welcome. This is hardware-adjacent experimental software: keep changes focused, preserve safety checks and distinguish implementation evidence from hardware evidence.

## Changes

- Put Windows-specific code under `windows/uefi/` and benchmark tooling under `tools/`. Keep upstream source history and license notices intact. Document any necessary changes to the shared core.
- Do not commit generated firmware, binaries, or downloaded NVIDIA installers. See [firmware provenance](firmware/NOTICE.md).
- For Python changes, run `python -m unittest discover -s tests -v`. For UEFI changes, use the Windows build described in [the port guide](windows/uefi/README.md) on an appropriate test environment.
- Explain what was tested and what remains untested. Passing unit tests or validating an EFI header is not a successful hardware unlock.

## Windows evidence

Use this repository's [issue tracker](https://github.com/piolpro/gpu-unlock-windows/issues) for port-specific bugs and validation reports. Include the port commit, GPU and PCI device ID, driver and Windows build, boot method, redacted boot report, and controlled before/after benchmark JSON if available. Use the same physical GPU and settings in both runs. Avoid reporting personal identifiers, recovery keys or tokens.

For issues that are independently reproducible in the original upstream project, see [Zagitta/gpu-unlock](https://github.com/Zagitta/gpu-unlock). Upstream reports are separate from Windows port validation.
