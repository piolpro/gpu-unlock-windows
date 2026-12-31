# Check GPU compatibility before booting

The Windows port currently uses the same device table as the original upstream project (checked against upstream commit `7eb51bccae0a0b7e599e084d971170e9a1e82d0c`). There are 87 NVIDIA PCI device IDs in this checkout. A listed ID means a recipe exists, **not** that the Windows port has been tested or that a card will unlock successfully. An absent ID is not a request to add it by hand; a marketing name or similar GPU generation cannot establish compatibility.

## Read-only inventory

With the normal NVIDIA driver loaded, run:

```powershell
python tools\gpu_compat.py --scan
```

This queries NVIDIA-SMI for the device name, PCI ID, bus ID and driver version. It does not execute EFI code or change firmware, drivers, power, or boot settings. It works as an inventory for other NVIDIA generations even when a recipe is unavailable.

Alternatively, obtain the Hardware Ids entry from Device Manager and pass it to the script with `--id`, or provide the four-digit NVIDIA device ID. Repeat `--id` for multiple devices. Use `--list` to see the IDs in the current repository, or `--json` for a JSON report. All of these work without CUDA or a GPU.

Exit status: `0` all queried IDs are listed; `1` at least one isn't; `2` a bad input or inventory failure. The report's `recipe_listed` field is not a hardware validation result.

## New devices and architectures

The current recipe table is restricted to the listed Turing, Ampere and Ada device IDs. Blackwell RTX 50-series has no matching path in this source. Other devices (including unlisted laptop and OEM variants) remain unverified. Report a GPU's exact hardware ID, model and driver version so compatibility can be assessed; never treat assignment to a similar family as sufficient evidence. Current upstream support: [original project's README](https://github.com/Zagitta/gpu-unlock#supported-gpus). NVIDIA's [supported driver product list](https://www.nvidia.com/en-us/drivers/details/274211/) describes driver compatibility, not this port's unlock compatibility.

See the [RTX 20/30/40 coverage inventory](RTX_COVERAGE.md) for per-model counts and gaps against NVIDIA’s driver product list.
