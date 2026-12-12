# Contributing

Contributions are welcome, but this repository is an experimental hardware-adjacent port. Changes should be small, evidence-backed, and easy to audit.

## Before opening a pull request

1. Keep the upstream unlock core in `kernel/gpu_unlock/` aligned with upstream unless the change is specifically required by the Windows port.
2. Put UEFI-specific compatibility code in `windows/uefi/` instead of weakening assumptions in the unlock core.
3. Do not commit generated NVIDIA firmware or downloaded installer artifacts.
4. Run the Windows build when possible:

   ```powershell
   powershell -ExecutionPolicy Bypass -File windows\uefi\build.ps1
   ```

5. Run the Python helper tests:

   ```powershell
   python -m unittest discover -s tests -v
   ```

6. State clearly whether the change was hardware-tested. A successful CI build is not hardware validation.

## Benchmark and hardware reports

Successful speedup reports belong in the upstream success discussion linked in the README. Open an issue here only for a Windows-port failure, missing speedup, regression, boot problem, or documentation defect, and include the evidence requested by the issue templates.

## Licensing

Project code is GPL-2.0-only. NVIDIA firmware and extracted firmware assets remain under NVIDIA's own terms and must not be committed.
