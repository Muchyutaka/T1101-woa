# T1101 hardware facts (from the stock ROM)

Sources: the stock package `Tecno-MegaPad-11-T1101-27.zip`
(SHA-256 `b6036b918296e308d842110c3aaf0df414cd628b172084079c66826209852c2b`),
its `MT6789_Android_scatter.txt`, `version.csv`, `boot.img`, `vendor_boot.img`
and `dtbo.img`, cross-checked with the community device tree
[Muchyutaka/android_device_tecno_T1101](https://github.com/Muchyutaka/android_device_tecno_T1101).
Where a value could not be confirmed, it says **UNVERIFIED**.

## Identity / build

| Item | Value | Source |
|---|---|---|
| Device | TECNO MegaPad 11, codename T1101, project `t1101_m1101` | scatter |
| SoC | MediaTek **MT6789 / MT8781** (Helio G99), 2× A76 + 6× A55 | preloader paths, `vendor_boot` DTB |
| Android | 14 (SDK 34) | device tree notes |
| Stock fingerprint | `TECNO/T1101-OP/TECNO-T1101:14/UP1A.231005.007/260625V1137:user/release-keys` | device tree notes (from stock) |
| Stock package build time | 2026-04-10 11:45 UTC (`Open/tool_custom.ini` timestamp 1775821514) | stock ROM |
| CPU clusters | 6× Cortex-A55 + 2× Cortex-A76 | `vendor_boot` DTB `/cpus` |
| GIC | GICv3, distributor `0x0C000000`, redistributor `0x0C040000` | `vendor_boot` DTB |

## Boot images

| Image | Value |
|---|---|
| `boot.img` | Android magic, **header v4**, 4096-byte page, kernel 19,659,735 B, ramdisk 1,380,093 B, signature 4096 B, empty cmdline |
| `vendor_boot.img` | `VNDRBOOT`, **header v4**, 4096-byte page, kernel load addr **`0x40000000`**, ramdisk addr `0x66f00000`, vendor ramdisk 28,628,949 B, cmdline `bootopt=64S3,32N2,64N2`, tags/DTB addr `0x47c80000`, DTB size 209,659 B |
| `dtbo.img` | 8,388,608 B, separate DTBO |

The `0x40000000` kernel load address is why the UEFI FD is built at
`0x40000000` (see `Resources/Configs/t1101.toml`).

## Memory / framebuffer

| Item | Value | Source |
|---|---|---|
| DRAM base | `0x40000000` | `vendor_boot` DTB `/memory` |
| `/memory` size in stock DTB | `0x40000000` (**1 GiB placeholder**) | `vendor_boot` DTB |
| Real DRAM size | **UNVERIFIED** (probed at runtime from EMI registers by Mu-Silicium) | — |
| Framebuffer base | **`0x7E605000`** (`atag,videolfb-fb_base_h/l`) | `vendor_boot` DTB `/chosen` |
| Framebuffer size | **`0x01BE0000`** (`atag,videolfb-vramSize`) | `vendor_boot` DTB `/chosen` |
| Panel name in bootloader | `nt36672e_fhdp_dsi_vdo_60hz_jdi_dphy_drv` | `vendor_boot` DTB `/chosen` |
| TEE / BL31 / GenieZone carveouts | **UNVERIFIED** (not present in stock DTB) | — |

Both framebuffer values may be patched by LK at run time. They are the only
display addresses used by this port; they are NOT Xiaomi values.

## Partitions (stock scatter, before any Morpheus split)

eMMC, 512-byte logical blocks (`storage_type: EMMC`, `preloader_emmc.img`
exists; Morpheus T1101 notes agree).

| Partition | Size |
|---|---|
| `preloader` (EMMC_BOOT1) | `0x100000` |
| `boot_a` / `boot_b` | `0x4000000` (64 MiB) |
| `vendor_boot_a` / `_b` | `0x4000000` (64 MiB) |
| `init_boot_a` / `_b` | `0x800000` |
| `dtbo_a` / `_b` | `0x800000` |
| `lk_a` / `lk_b` | `0x400000` |
| `super` | `0x240000000` |
| `userdata` | `0xc0000000` (48 GiB, pre-split) |
| `metadata`, `nvram`, `nvdata`, `nvcfg` | `0x2000000`, `0x4000000`, `0x4000000`, `0x2000000` |

With Morpheus installed the **live** table is renamed/resized: only the active
ROM owns `boot_a`/`super`/`userdata`; Main is `m2_*` while ROM 2 is active and
ROM 2 is `r2_*` while Main is active. Always read it from the tablet
(`fastboot oem rom list` / `oem rom info`) before any storage work. The
scatter sizes above are the pre-split stock layout only.

**Do not flash:** `preloader*`, `lk*`, `tee*`, `gz*`, `vbmeta*`, `super`,
`vendor_boot*`, `init_boot*`, `dtbo*`, `nvram`, `nvdata`, `nvcfg`, `proinfo`,
`persist`, `protect1/2`, `seccfg`, `efuse`, `otp`, `md1img*`, `flashinfo`,
partition tables, and every `m2_*` / `r2_*` partition.

## Display

| Item | Value |
|---|---|
| Panel | 1200 × 1920, 90 Hz ("fhd,dsi,vdo,90hz,x1101") |
| Panel variants | `jd9366ts` (JD9366TS, `dj,hjc`) and `icnl9951r` (Chipone ICNL9951R, `hjr,hkc`) |
| DSI | `dsi@14013000`, MIPI TX `0x11F60000` |
| OVL | `disp_ovl0@14005000`, `disp_ovl0_2l@14006000` |
| PWM backlight | `disp_pwm0@1100E000` |
| GOP | SimpleFbDxe at 1200×1920×32 using the LK framebuffer above (Mu-Silicium) |

## Touch

| Item | Value |
|---|---|
| Controller | Jadard `jadard,jdcommon` + `adaptive-touchscreen` (Chipone properties also present for the other panel variant) |
| Bus | SPI0 `0x1100A000` |
| IRQ GPIO | 9 |
| Reset GPIO | 152 |
| Panel coords | 1200 × 1920 (`0x4B0 × 0x780`) |
| Windows driver | none yet (not part of the first boot; later stage) |

`vendor_boot` DTB also contains a stale `/touch_panel` node compatible
`goodix,touch`; the real controller from DTBO is Jadard/Chipone.

## Buttons

| Input | Value |
|---|---|
| Power | MT6366 PMIC key, `mt6366keys/power`, `linux,keycodes = 116` |
| Volume up | **UNVERIFIED**: mapped to the MT6366 "home" PMIC key as a guess; stock DTB only declares the power key |
| Volume down | **UNKNOWN**: no GPIO pin found in the stock DTB; left disabled in `KeypadDeviceLib` |
| Hall sensor | `hall_1`, `mediatek,hall` (lid/keyboard cover, later stage) |

## Storage

| Item | Value |
|---|---|
| eMMC | MSDC-0 `0x11230000`, top `0x11F50000` (`mediatek,mt6789-mmc`) |
| SD | MSDC-1 `0x11240000`, top `0x11EF0000` |
| Sector size | 512 B (eMMC) |
| Mu-Silicium config | `gMediaTekPkgTokenSpaceGuid.PcdStorageIsEMMC = TRUE` |
| UFS `0x11270000` | **not present** in this ROM; the community "UFS" note does not match T1101 stock firmware. ROM wins. |

Storage access in this stage is **read-only** (listing/discovery only).

## USB / power / audio

| Item | Value |
|---|---|
| USB controller | MT6789 MUSB 2.0 `usb0@11200000`, PHY `0x11F40000` |
| Type-C/PD controller | RT1711H-compatible `usb_type_c@4e` (RT-tcpc) |
| Chargers | ETA6937 `0x6A`, Southchip SC8950 `0x6B` (switched charger) |
| PMIC | MT6366 (`pwrap@10026000`), MT6375 charger node (disabled in DTB), RT5133 `0x18` |
| Speaker amps | AW87xxx `0x58` and `0x5B` |
| Modem | MT6789 Gen97 (`dpmaif`, `ccif`) |
| Wi-Fi/BT | MT6631 ConnSys (`consys@18002000`) |
| Fingerprint | `goodix_fp` node (side-mounted, later stage) |

## Exception level / GenieZone

- Mu-Silicium `Sec` supports entering from EL1 or EL2
  (`Sec/AArch64/ModuleEntryPoint.S`); the actual EL is printed by the DEBUG
  build at boot.
- T1101 stock firmware contains the GenieZone/Trustonic trusted environment
  (`trusty`, `mtee`, `nebula`, `gz` nodes in the stock DTB). Whether multiple
  cores/PSCI work under UEFI with the current Morpheus LK is **UNVERIFIED**;
  a known reference hard problem on this SoC.

## Not copied from the Xiaomi reference

The upstream `stonePkg` values for the BL31/TrustZone/SCP/SSPM carveouts,
display address/size, button GPIOs, UFS assumption and SMBIOS strings are
**not** used. `t1101Pkg` keeps only the generic low-DRAM UEFI layout
(`0x40000000` FD, `0x40200000` stack, `0x40280000` DXE heap) plus the T1101
framebuffer and MMIO ranges listed above. If the tablet hangs before the
screen comes up, the low-DRAM carveout assumption is the first thing to check.
