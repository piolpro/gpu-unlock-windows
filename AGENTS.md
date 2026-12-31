# Windows port development notes

The Windows UEFI application lives in `windows/uefi/`; the inherited Linux unlock core is kept in `kernel/gpu_unlock/`. Make focused, auditable changes and preserve existing hardware safety gates, upstream attribution and license notices. Keep generated firmware and binaries out of commits.

For Python helper changes, run `python -m unittest discover -s tests -v`. Never describe a build or local unit test as real Windows hardware validation. Report Windows-specific issues and benchmark evidence in this repository rather than routing them automatically to upstream. Do not include private keys, recovery keys or other secrets in reports.
