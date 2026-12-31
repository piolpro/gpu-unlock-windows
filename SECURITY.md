# Security policy

This project runs before Windows and changes GPU firmware initialization. Treat boot configuration, BitLocker state, and unsigned EFI executables as security-sensitive.

## Supported versions

Only the latest commit on `main` and the newest tagged release receive fixes. The Windows UEFI port is experimental; broad hardware compatibility and reproducible benchmark evidence remain unverified.

## Reporting a vulnerability

Do not open a public issue for a vulnerability that could expose a user's boot process, firmware, recovery keys, or data. Open a private GitHub security advisory for this repository, or contact the maintainer through the profile linked from <https://github.com/piolpro>.

Include:

- the affected commit, release, or CI artifact hash
- whether the issue is specific to the Windows UEFI port or also exists upstream
- reproduction steps and the relevant portion of `GPU-UNLOCK\REPORT.TXT`
- impact and any mitigation

## Operational safety

- Use a known-good Windows boot path before testing.
- Keep the BitLocker recovery key available before changing Secure Boot or boot entries.
- Verify artifact hashes and build provenance when using a downloaded release.
- Do not install an EFI executable copied from an untrusted third party.
