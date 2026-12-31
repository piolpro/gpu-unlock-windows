# RTX 20/30/40 coverage inventory

Snapshot: NVIDIA driver 610.43.03, checked 2026-12-31. This is a read-only comparison of official driver product names and the port’s existing PCI device table, **not an expansion of the hardware unlock or proof of compatibility**. RTX 50-series is outside this audit.

Source: [NVIDIA Supported GPU Products, driver 610.43.03](https://download.nvidia.com/XFree86/Linux-x86_64/610.43.03/README/supportedchips.html). Group rows by their GeForce RTX 20xx, 30xx or 40xx marketed series, count distinct four-digit device IDs, and compare membership against `kernel/gpu_unlock/recipes.c`. Subsystem variants collapse to their base device ID; identical marketing names with different IDs remain distinct. Driver support does not establish unlock support.

| Series | NVIDIA device IDs | Already listed | Unlisted |
| --- | ---: | ---: | ---: |
| RTX 20 series | 35 | 16 | 19 |
| RTX 30 series | 48 | 27 | 21 |
| RTX 40 series | 25 | 17 | 8 |
| **Total** | **108** | **60** | **48** |

The port’s complete device table has 87 entries, of which 60 match these GeForce products in this driver snapshot. The remaining entries are outside this comparison; they are not counted as supported GeForce products. The separate TITAN RTX entry in NVIDIA’s current driver table is not listed in this port, despite the old documentation mentioning the name.

## Coverage by advertised model

“Listed” means that a device ID is present in the existing recipe table only. Some products share IDs or appear under more than one product name, so row counts must not be summed. No row constitutes a Windows hardware test result.

| Product name | Device IDs | Listed | Unlisted |
| --- | ---: | ---: | ---: |
| RTX 2050 | 4 | 0 | 4 |
| RTX 2060 | 8 | 3 | 5 |
| RTX 2060 SUPER | 3 | 3 | 0 |
| RTX 2060 with Max-Q Design | 1 | 0 | 1 |
| RTX 2070 | 6 | 2 | 4 |
| RTX 2070 SUPER | 5 | 3 | 2 |
| RTX 2070 SUPER with Max-Q Design | 2 | 0 | 2 |
| RTX 2070 with Max-Q Design | 4 | 0 | 4 |
| RTX 2080 | 4 | 2 | 2 |
| RTX 2080 SUPER | 3 | 1 | 2 |
| RTX 2080 SUPER with Max-Q Design | 2 | 0 | 2 |
| RTX 2080 TI | 2 | 2 | 0 |
| RTX 2080 with Max-Q Design | 2 | 0 | 2 |
| RTX 3050 | 3 | 1 | 2 |
| RTX 3050 4GB Laptop GPU | 1 | 0 | 1 |
| RTX 3050 6GB Laptop GPU | 2 | 0 | 2 |
| RTX 3050 A Laptop GPU | 3 | 0 | 3 |
| RTX 3050 Laptop GPU | 4 | 0 | 4 |
| RTX 3050 OEM | 1 | 1 | 0 |
| RTX 3050 TI Laptop GPU | 5 | 0 | 5 |
| RTX 3060 | 5 | 5 | 0 |
| RTX 3060 Laptop GPU | 7 | 2 | 5 |
| RTX 3060 TI | 4 | 4 | 0 |
| RTX 3070 | 2 | 2 | 0 |
| RTX 3070 Laptop GPU | 2 | 2 | 0 |
| RTX 3070 TI | 2 | 2 | 0 |
| RTX 3070 TI Laptop GPU | 2 | 2 | 0 |
| RTX 3080 | 3 | 3 | 0 |
| RTX 3080 Laptop GPU | 2 | 2 | 0 |
| RTX 3080 TI | 1 | 1 | 0 |
| RTX 3080 TI Laptop GPU | 2 | 0 | 2 |
| RTX 3090 | 1 | 1 | 0 |
| RTX 3090 TI | 1 | 1 | 0 |
| RTX 4050 Laptop GPU | 2 | 1 | 1 |
| RTX 4060 | 2 | 1 | 1 |
| RTX 4060 Laptop GPU | 2 | 2 | 0 |
| RTX 4060 TI | 3 | 2 | 1 |
| RTX 4070 | 2 | 2 | 0 |
| RTX 4070 Laptop GPU | 2 | 0 | 2 |
| RTX 4070 SUPER | 1 | 1 | 0 |
| RTX 4070 TI | 1 | 1 | 0 |
| RTX 4070 TI SUPER | 2 | 2 | 0 |
| RTX 4080 | 1 | 1 | 0 |
| RTX 4080 Laptop GPU | 2 | 0 | 2 |
| RTX 4080 SUPER | 1 | 1 | 0 |
| RTX 4090 | 1 | 1 | 0 |
| RTX 4090 D | 1 | 1 | 0 |
| RTX 4090 Laptop GPU | 2 | 1 | 1 |

For a specific card, use the [read-only inventory tool](COMPATIBILITY.md) to check the exact hardware ID on the installed driver. No allowlist or firmware code is changed by this audit. Do not equate an identical product name with a matching device or hardware-verified result.
