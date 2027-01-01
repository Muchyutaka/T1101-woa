# T1101-woa

First UEFI boot for **TECNO MegaPad 11 (T1101 / MediaTek MT6789 / Helio G99)**,
built on [Project Silicium Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium).
First step toward Windows 11 ARM64 on the tablet. A RAM-only `fastboot boot`
test reached UEFI DXE/GOP/BDS on hardware; it reports no operating system
because this image intentionally has no UFS/storage driver. It is **not** a
Windows boot and has not been flashed.

> Safety: this repo is source-only for a RAM boot test (`fastboot boot`).
> Nothing here flashes the tablet. ROM 2 (your data) must never be touched.
> See [docs/first-boot.md](docs/first-boot.md) before running anything.

## Status

- UEFI target `t1101Pkg` derived from upstream `Platforms/Xiaomi/stonePkg`
  (same MT6789 SoC); hardware values are taken from the T1101 stock firmware,
  runtime logs, or marked inferred/unknown in [docs/hardware.md](docs/hardware.md).
- **Current milestone (2027-01-01):** build `390f5ca` / SHA-256
  `4a0848dd…2f8e` booted from RAM to the Project Silicium logo, UEFI debug
  log and BDS "Failed to Find an Operating System!" screen. The live
  framebuffer was `0xFE41A000`, vram size `0x1AC0000`, GOP stride 1216 px;
  RamManager reported the expected 8 GiB RAM span.
- Next blocker: on-device UFS enumeration. The current test build includes an
  experimental MT6789 UFS HC adapter plus EDK2 UFS/SCSI/Block I/O stack; it has
  not yet been hardware-tested. USB mass-storage host support remains absent.
  ACPI, Windows drivers and Windows deployment are later stages (reference:
  `SAN_Device_Itel_P13001L`, `MT6789_ACPI`, `MT6789_Windows_Drivers`,
  `mt6789-mali-winarm64`, `SAN_I_Tools`).

## How it builds

Builds run in **GitHub Actions** (`.github/workflows/build.yml`) because the
local PC did not meet the working minimums (2 threads / 3.6 GiB RAM vs 4
threads / 8 GiB). The same script works locally on a bigger Linux PC:

```bash
bash scripts/build.sh DEBUG      # -> out/Mu-t1101.img + .sha256
```

The script fetches Mu-Silicium at a pinned commit
(`990ac6e0c4fdfcc2af6976f1c93e76b9b1eade67`), its submodules, overlays
`platform/Tecno/t1101Pkg` and `Resources/Configs/t1101.toml`, and runs
`build_uefi.py -d t1101`. No stock ROM files are used or committed; the build
is source-only.

Download the untested artifact:

```bash
gh run list -R Muchyutaka/T1101-woa -L 3
gh run download -R Muchyutaka/T1101-woa <run-id> -n t1101-uefi-untested -D download
```

## Repo layout

```
platform/Tecno/t1101Pkg/      T1101 UEFI platform (dsc/fdf/DeviceBuild/Libs)
Resources/Configs/t1101.toml  FD base/size + boot header v4 config
scripts/build.sh              single build entry point (local + CI)
.github/workflows/build.yml   CI: build + upload untested image artifact
docs/hardware.md              T1101 hardware facts from stock ROM + unknowns
docs/first-boot.md            backup, RAM test, rollback, what to send back
```

## Credits and licenses

- **Mu-Silicium / Project Silicium** — UEFI base, MT6789 silicon package,
  BootShim, `t1101Pkg` is adapted from its `stonePkg` (BSD-2-Clause-Patent;
  original copyright headers kept in copied files).
- **Project Mu / Microsoft** — EDK II/Mu base used by Mu-Silicium.
- **ahsanihlwn / RennsProject SAN I** — method and safety references:
  [SAN_UEFI_Utility](https://github.com/ahsanihlwn/SAN_UEFI_Utility),
  [SAN_Device_Itel_P13001L](https://github.com/ahsanihlwn/SAN_Device_Itel_P13001L)
  (same-chip reference board, later stages).
- **Fluffycakes212** — Morpheus (partition naming/safety reference).
- T1101 device/recovery notes under the repository owner's
  [`Muchyutaka/android_device_tecno_T1101`](https://github.com/Muchyutaka/android_device_tecno_T1101)
  are used as secondary source material; the primary source is the stock ROM.
- This repo's own scripts/docs: BSD-2-Clause-Patent (see `LICENSE`).
