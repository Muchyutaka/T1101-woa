# T1101 hardware facts (from the stock ROM)

Every claim is tagged:

- **[V] verified** — read directly from the stock ROM files listed below (or
  stated by the device owner, marked "owner").
- **[I] inferred** — derived from ROM data but not directly stated (reason
  given).
- **[U] unknown / unverified** — not proven from the ROM; must be tested.

Sources: stock package `Tecno-MegaPad-11-T1101-27.zip`
(SHA-256 `b6036b918296e308d842110c3aaf0df414cd628b172084079c66826209852c2b`),
its `MT6789_Android_scatter.txt`, `version.csv`, `boot.img`, `vendor_boot.img`,
`vendor_boot-debug.img`, `dtbo.img`, `lk.img`, plus the device owner's
[Muchyutaka/android_device_tecno_T1101](https://github.com/Muchyutaka/android_device_tecno_T1101)
device-tree/recovery notes. That repo is a secondary source generated from or
based on the same device, not independent hardware verification.

## Identity / build

| Item | Value | Status |
|---|---|---|
| Device | TECNO MegaPad 11, codename T1101, project `t1101_m1101` | [V] scatter, LK strings |
| SoC | MediaTek **MT6789 / MT8781** (Helio G99), 2× A76 + 6× A55 | [V] preloader paths, `vendor_boot` DTB (`mediatek,MT6789`, 8 CPU nodes) |
| Stock package version | `version.csv`: rows `Base` and `Open`; `Open/tool_custom.ini` build prefix `TECNO/T1101-OP/TECNO-T1101:14` | [V] |
| Stock build time | 2026-04-10 11:45 UTC (timestamp 1775821514) | [V] `Open/tool_custom.ini` |
| Stock fingerprint | `TECNO/T1101-OP/TECNO-T1101:14/UP1A.231005.007/260625V1137:user/release-keys` | [I] from community device-tree notes generated from stock; not re-read from `super.img` here |
| GIC | GICv3, distributor `0x0C000000`, redistributor `0x0C040000` | [V] `vendor_boot` DTB |

## Boot images

| Image | Value | Status |
|---|---|---|
| `boot.img` | `ANDROID!`, header **v4**, page 4096, kernel 19,659,735 B, ramdisk 1,380,093 B, signature 4096 B, empty cmdline | [V] parsed header |
| `vendor_boot.img` | `VNDRBOOT`, header **v4**, page 4096, `kernel_addr` `0x40000000`, `ramdisk_addr` `0x66f00000`, vendor ramdisk 28,628,949 B, cmdline `bootopt=64S3,32N2,64N2`, `dtb_addr`/`tags_addr` `0x47c80000`, DTB 209,659 B | [V] parsed header |
| `vendor_boot-debug.img` | contains the same DTB (identical chosen/atag values) | [V] |
| `dtbo.img` | 8,388,608 B, separate DTBO | [V] |

`kernel_addr = 0x40000000` in the vendor_boot header is the basis for building
the UEFI FD at `0x40000000` (`Resources/Configs/t1101.toml`); for `boot.img` v4
(no load address field) the same base as the reference MT6789 platform is used
— **[I]**.

## Storage — UFS

| Item | Value | Status |
|---|---|---|
| Storage type | **UFS** | [V] owner statement; `vendor_boot` DTB node `/soc/ufshci@11270000` (`compatible = mediatek,mt8183-ufshci`, `reg = 0x11270000 + 0x2300`, IRQ `0x89`, clocks `ufs/ufs_mp/unipro_tick/unipro_sys/ufs_aes/ufs_ck`, `vcc-supply`); `fstab.mt6789` uses `sysfs_path=/sys/devices/platform/soc/11270000.ufshci`; `lk.img` contains `/soc/ufshci@11270000` and UFS driver/strings |
| UFS host base / size | `0x11270000` / `0x2300` | [V] DTB `reg` |
| UFS logical sector size / LUN layout | **4096 B logical + physical (`4Kn`)**; LUN 0 = 4 MiB (`sda`), LUN 1 = 4 MiB (`sdb`), **LUN 2 = 238.34 GiB data LUN (`sdc`, 78 partitions)** | [V] live ADB sysfs `/sys/block/sd*/queue`, SCSI target `0:0:0:{0,1,2}` |
| UFS chip / IRQ | SK hynix `HN8T162EHKX041` rev `A003`; Linux IRQ `169` = DTB SPI `0x89` + 32 | [V] live ADB `vendor/model/rev`, `/proc/interrupts` |
| Live partition table (with Morpheus split) | captured read-only via `/dev/block/by-name` and `/proc/partitions`; Main active: `boot_a=sdc69`, `super=sdc77`, `userdata=sdc78`; ROM 2: `m2_boot=sdc33`, `m2_super=sdc63`, `m2_userdata=sdc67` | [V] live ADB; raw GPT not dumped |
| Scatter file | contains generic MTK EMMC and UFS layout blocks; NOT evidence of eMMC | [V] file content; storage type is UFS per above |
| Morpheus T1101 port note "eMMC 512 byte blocks" | contradicts the owner statement + DTB UFS node; treated as stale | [V] contradiction noted |

`PcdStorageIsEMMC` is `FALSE`. MsdcDxe, EmmcDxe and SdDxe remain removed.
The UFS test stack contains `Mt6789UfsHcDxe` plus EDK2 `UfsPassThruDxe`,
`ScsiBusDxe` and `ScsiDiskDxe`. The first minimal adapter timed out during NOP/
device initialization despite healthy controller registers; the next build
replaced it with an MT6789-specific sequence adapted from the public
`cpday11-dev/edk2-mt6789` reference (BSD-2-Clause-Patent): ref-clock setup, UFS
reset SMC, HCE/link callbacks, UniPro setup, DMA bounce buffers and cache
maintenance. It is intended for controller, LUN and GPT enumeration; no UFS
write/format application is included. `DiskIoDxe`, `PartitionDxe` and `Fat`
are present, but normal BDS enumeration is read-only. The uncompressed FVMAIN
volume was about 99% full after this addition, so further drivers/apps may
require removing unused applications.

### Live ADB evidence (2027-01-02, read-only KernelSU shell)

Commands were limited to `getprop`, `cat /proc/...`, `ls`, sysfs reads and
`adb pull /sys/firmware/fdt`; no partition reads/writes, remount or reboot.
Raw captures (including the live FDT) stay outside this repository in
`stock/runtime-20270102/` because they may contain device identifiers.

- Running ROM: **Main / ROM 1** — `/data` is `dm-51 -> sdc78` (`userdata`),
  and Main `super -> sdc77`. `m2_*` ROM 2 partitions exist but are unmounted.
- `/proc/iomem` real RAM spans include `0x48402000-0x6fffffff`; the SAN UEFI
  island `0x52000000-0x5A000000` lies inside it. Nearby reservations to avoid:
  `aee_lk 0x50700000-0x50efffff`, Android initrd `0x66f00000-0x69b35fff`,
  TEE `0x70000000-0x75ffffff`, framebuffer `0xfe419000-0xffff6fff`.
- Live FDT `reserved-memory` now carries addresses (the stock file only had
  one un-addressed node): TEE `0x70000000+0x6000000`, BL31
  `0x48200000+0x200000`, GZ `0x7ec00000+0x1200000`, SSPM `0x9fe70000`,
  MCUPM `0x7fea0000`, modem chunks at `0x8c000000/0x8e000000/0xde000000…`,
  and `mblock-15-framebuffer 0xfe41a000+0x1bdd000`.
- A 16 GiB microSD/MMC is attached at `mmc@11240000` (`mmcblk0`, 512 B); it is
  separate from UFS and must not be confused with internal storage.

## Memory map

| Item | Value | Status |
|---|---|---|
| DRAM base | `0x40000000` | [V] `vendor_boot` DTB `/memory` |
| `/memory` size in stock DTB | `0x40000000` (1 GiB) — placeholder, not real DRAM size | [V] value; [I] placeholder |
| Real DRAM size | 8 GiB: RAM physical span `0x40000000`–`0x240000000`; `RamManagerDxe` mapped the free ranges around UEFI and the framebuffer | [V] on-screen RAM-manager ranges during the 2027-01-01 RAM boot; matches TECNO specs |
| Reserved memory in stock DTB | one node: `/reserved-memory/ssmr-reserved-cma_memory`, `shared-dma-pool`, `size = 0x10000000` (256 MiB), `alignment = 0x01000000`, **no `reg`** | [V] |
| TEE / BL31 / GenieZone carveout addresses | nodes `trusty/mtee`, `gz-main`, `nebula` exist but carry no addresses in the DTB | [U] |
| Other reserved blocks (`mblock`) | not present in any ROM file extracted here | [U] |

### What `t1101Pkg/Library/MemoryMapLib/MemoryMapLib.c` declares

| Entry | Address / size | Status |
|---|---|---|
| UEFI FD | `0x40000000` / `0x200000` | [I] matches `kernel_addr` and reference MT6789 layout; not proven on T1101 |
| UEFI Stack | `0x40200000` / `0x40000` | [I] reference low-DRAM layout |
| DXE Heap | `0x40280000` / `0x3C00000` (60 MiB) | [I] reference layout; does not overlap any address named in the stock DTB, but unknown TEE/BL31 carveouts could still collide — [U] |
| Display Reserved | static fallback `0x7E605000` / `0x01BE0000`; **runtime-verified** `0xFE41A000` / `0x1AC0000` | Static [U] placeholder; runtime values [V] from the on-screen UEFI log and consistent RAM range |
| UFSHCI | DTB reg `0x11270000` / `0x2300`; UEFI MMU mapping rounded to `0x3000` | [V] DTB; mapping rounding required by ArmMmuLib |
| MSDC-0 / MSDC-1 / tops | `0x11230000` `0x10000`, `0x11240000` `0x1000`, `0x11F50000`, `0x11EF0000` | [V] DTB `mmc@11230000`, `mmc@11240000` (MMIO only; no driver bound) |
| GIC D / GIC R / TopCkGen / InfraCfgAO / Pinctrl / Watchdog / APMixed / PWRAP / EMI / OVL | as in `MemoryMapLib.c` | [V] DTB `reg` properties |

Reserved-region check: the only reserved node in the ROM (`ssmr-reserved-cma_memory`)
has no address, so overlap cannot be computed; 256 MiB at 16 MiB alignment must
be assumed to live somewhere in DRAM at runtime. **[U]**

## Framebuffer and display

**The UEFI display path is now working as of build `390f5ca` / SHA-256
`4a0848dd…2f8e`.** The runtime framebuffer address/size and 1216-pixel stride
are functionally verified by readable UEFI text, the Project Silicium logo and
the BDS screen. The static ROM values remain placeholders.

- The stock DTB `/chosen` has `atag,videolfb-fb_base_h/l = 0x7E605000`,
  `atag,videolfb-vramSize = 0x01BE0000`, `atag,videolfb-fps = 6000`,
  `atag,videolfb-lcmname = nt36672e_fhdp_dsi_vdo_60hz_jdi_dphy_drv`. [V]
- `nt36672e_...` is **not** a T1101 panel; T1101 uses `jd9366ts` or
  `icnl9951r` (DTBO + LK panel drivers). The same DTB is inside
  `vendor_boot-debug.img`, so this is a build-time placeholder from another
  product/generic config, not a live LK value. [V] for the mismatch; [I] placeholder.
- 0x7E605000 + 0x01BE0000 = 0x801FF000, which is past the DTB's own
  `/memory` end (0x80000000) — the atag values are not self-consistent. [V]
- `lk.img` contains `vm_framebuffer`, `fb_mblock query failed`,
  `mt_get_tempfb_addr`, and `%s, %d, fb_base:0x%llx, fb_va:0x%llx, size:%u`
  strings: LK locates/allocates the framebuffer through its mblock mechanism at
  runtime. No fixed fb base, vram size or stride constant was found in the ROM
  or LK. [V] strings; address/size/stride [U]
- **RAM-boot observations:**
  - Build `dcf6fe9` / SHA-256 `9d171c89…0c050c`: backlight turned on and a
    small unrecognizable/garbled shape appeared near the top, with most of the
    panel empty. [V user report]
  - Build `f2a892a` / SHA-256 `0d9e0055…25cd4`: the stride/alpha fixes made
    the DEBUG header readable (`Project Silicium for TECNO MegaPad 11`,
    firmware build line). Boot then stopped at an MMU mapping error:
    `UpdateRegionMapping RegionStart: 0x11270000 or RegionLength: 0x2300 are
    not page aligned!` / `Failed to Configure MMU ... Invalid Parameter`.
    [V user report] The DTB's UFSHCI `reg` size is `0x2300`; ArmMmuLib
    requires page-aligned mapping lengths. The next build rounds every memory
    region length up to 4 KiB (UFSHCI becomes `0x3000`).
  - Build `390f5ca` / SHA-256 `4a0848dd…2f8e`: **UEFI DXE, GOP, logo, BDS and
    RamManager ran successfully.** The photographed/transcribed on-screen
    line was `T1101 FB region: base=FE41A000 len=0x1AC0000; OVL addr=0x0
    pitch=0x0 srcsize=0x0`, followed by `T1101 GOP: 1200x1920,
    PixelsPerScanLine=1216`. The logo and BDS text were visible, then BDS
    reported `Failed to Find an Operating System!` because no storage/USB
    controller driver is present. [V user transcript]
- **Runtime framebuffer values are internally confirmed.**
  `0xFE41A000 + 0x1AC0000 = 0xFFEDA000`; RamManager's final free-RAM range
  starts at `0xFFEDA000`, exactly after the framebuffer reservation, and ends
  at `0x240000000` (`0x40000000` + 8 GiB). Also,
  `0x1AC0000 = 3 × (1216 × 1920 × 4) + 0x8000`, consistent with MTK's aligned
  triple-buffer allocation. [V arithmetic consistency with on-screen ranges]
- **Stride / pitch:** MTK LK aligns the framebuffer width to
  `MTK_FB_ALIGNMENT = 32` pixels (1200 → 1216; byte pitch 4864). The raw OVL
  pitch register read as zero in UEFI, so the build used the 1216-pixel
  fallback; the readable logo/text functionally verifies that stride. [I
  source alignment; V functional display result]
- **Correct OVL pitch register is `0x14005044` (`OVL0 + 0x044`).** Upstream
  Linux, MediaTek's MT6789 kernel and the MT6768 `fbdiag` code all define
  `OVL_L0_PITCH = 0x044`; `0x034` is `OVL_L0_SRCKEY`. The community
  `mtk_disp_g99.c` U-Boot file that used `0x034` has the wrong pitch offset.
  [V source cross-check]
- **Likely cause of the garbled top shape:** the DEBUG build's on-screen log is
  drawn by `FrameBufferSerialPortLib`, whose upstream `FB_STRIDE` is hardcoded
  to `FB_WIDTH * FB_BPP = 4800` bytes. If LK's real pitch is 4864 bytes, each
  font row is placed 64 bytes (16 px) from the hardware scanout position; the
  error accumulates through each 24-pixel-tall character, turning text into
  unrecognizable shapes near the top. The T1101 override now reads
  `OVL0_L0_PITCH` and uses that stride for the debug log; `SimpleFbDxe` uses the
  same register for GOP `PixelsPerScanLine`, with 1216 px as fallback. [I root
  cause; pending on-screen confirmation]
- **Per-pixel alpha:** MTK OVL layer 0 has AEN (per-pixel alpha) enabled by LK
  in the community diagnostic. EDK GOP pixels treat the fourth byte as reserved,
  so `SimpleFbDxe` clears `OVL0_L0_CON` (`0x14005030`) bit 8 and sets constant
  alpha `0xFF`; the framebuffer debug text also uses opaque black cell
  backgrounds. [I from MTK OVL register documentation/community diagnostic]
- **Runtime discovery result:** in the successful boot, direct
  `OVL0_L0_ADDR` / `PITCH` / `SRC_SIZE` and `RDMA0_MEM_ADDR` reads were zero
  from UEFI. The FDT parser therefore supplied the real base/length
  (`FE41A000` / `1AC0000`), either from the saved `x0` pointer or the
  `0x47C80000` DTB mapping; the exact FDT source was not printed. Why OVL0
  reads zero is unknown: the active layer may be `disp_ovl0_2l@14006000`, the
  display register block may be in a different state after LK handoff, or the
  path may be secured. A future diagnostic build should also dump OVL0_2L
  (`0x14006000`) and RDMA0. The static `0x7E605000` entry is only a last-resort
  fallback and is now known not to be the live address.
- **GOP size note:** the source at commit `390f5ca` sets
  `FrameBufferSize = 1200 × 1920 × 4 = 0x8CA000`. The video transcript lists
  `0x8E8000`, which is instead the stride-aware visible size
  `1216 × 1920 × 4`; the transcriber noted that some hex values were normalized
  from neighboring values. Treat `0x8E8000` as likely transcription
  normalization unless a clear photo of that line shows otherwise. The actual
  reserved LK vram region is `0x1AC0000`.
- Online specs (TECNO/GSMArena/Carisinyal): 8 GB LPDDR4X, **UFS 2.2**
  (128/256 GB), microSD slot, 1200×1920 IPS 90 Hz, 8000 mAh — consistent with
  the DTB/UFS-node evidence. [V for UFS node; online specs secondary]
- LK panel drivers found in `lk.img`: `jd9366ts_fhd_dsi_vdo_dj_hjc_90hz_x1101_lcm_drv`
  and `icnl9951r_fhd_dsi_vdo_hjr_hkc_90hz_x1101_lcm_drv`. [V]

Panel facts: [V] from `dtbo.img`

| Item | Value |
|---|---|
| Panel variants | `jd9366ts` (`fhd,dsi,vdo,dj,hjc,90hz,x1101`) and `icnl9951r` (`fhd,dsi,vdo,hjr,hkc,90hz,x1101`) |
| Resolution | 1200 × 1920 — from touch `jadard,panel-coords = 0x4B0 × 0x780` and `chipone,x-res/y-res = 0x4AF/0x77F` (max coords) |
| Refresh | 90 Hz (compatible strings; the DTB fps atag says 6000 = placeholder) |
| Panel GPIOs | `reset-gpios` 85, `tpreset-gpios` 152, `bias-gpios` 55/54 |
| DSI / OVL / PWM | `dsi@14013000`, `mipi_tx_config@11F60000`, `disp_ovl0@14005000`, `disp_ovl0_2l@14006000`, `disp_pwm0@1100E000` |
| GOP mode | 1200×1920×32 (from the resolution above) — [I] |

## Touch — [V] from `dtbo.img` and `vendor_boot.dtb`

| Item | Value |
|---|---|
| Controller | `jadard,jdcommon` + `adaptive-touchscreen` (Chipone properties present in the same node for the other panel variant) |
| Bus | SPI0 `0x1100A000` (`spi0@1100a000`, mediatek,mt6789-spi) |
| IRQ / reset GPIO | 9 / 152 |
| Panel coords | 1200 × 1920 (`0x4B0 × 0x780`) |
| Note | `vendor_boot` DTB also has a stale `/touch_panel` node compatible `goodix,touch`; DTBO node is the real one |
| Windows driver | none yet (later stage) |

## Buttons

| Input | Value | Status |
|---|---|---|
| Power | MT6366 PMIC key: `/soc/pwrap@10026000/mt6366/mt6366keys/power`, `linux,keycodes = 116` (KEY_POWER) | [V] |
| Keypad controller | `/soc/kp@10010000`: `compatible = mediatek,kp`, reg `0x10010000` size `0x1000`, IRQ `0x6A`, `mediatek,key-debounce-ms = 1024`, `mediatek,hw-map-num = 72`, `mediatek,hw-init-map` first entry = `114` (`KEY_VOLUMEDOWN`); **no `mediatek,hw-map` property and no child key nodes** | [V] |
| Volume up / volume down | **unknown** — kp@10010000 exists but its key matrix codes are not in the DTB. Both are disabled in `KeypadDeviceLib`. The PMIC "home" key is no longer used. | [U] |
| Hall sensor | `hall_1`, `mediatek,hall` | [V] |

## USB / power / audio — [V] from `dtbo.img` unless noted

| Item | Value |
|---|---|
| USB controller | MT6789 MUSB 2.0 `usb0@11200000`, PHY `0x11F40000` (`vendor_boot` DTB) |
| Type-C/PD | RT1711H-compatible `usb_type_c@4e` (RT-tcpc) |
| Chargers | ETA6937 `0x6A` (`mediatek,eta6937`), Southchip SC8950 `0x6B` (`southchip,sc8950`) |
| PMIC | MT6366 (`pwrap@10026000`); MT6375 node (`status = disabled`); RT5133 `0x18` |
| Speaker amps | AW87xxx `0x58` and `0x5B` |
| Modem | MT6789 Gen97 (`dpmaif`, `ccif`) (`vendor_boot` DTB) |
| Wi-Fi/BT | MT6631 ConnSys `consys@18002000` (`vendor_boot` DTB) |
| Fingerprint | `goodix_fp` node (later stage) |

## Exception level / GenieZone

- Mu-Silicium `Sec` can enter from EL1 or EL2
  (`Sec/AArch64/ModuleEntryPoint.S`); the actual EL on T1101 is **[U]** until
  the DEBUG build prints it at boot.
- Stock DTB contains `trusty` / `mtee` / `gz-main` / `nebula` nodes
  (GenieZone present). Whether SMP/PSCI work under UEFI with the current
  Morpheus LK is **[U]**.

## Not copied from the Xiaomi reference

`stonePkg` values for BL31/TrustZone/SCP/SSPM carveouts, display
address/size/stride, button GPIOs, UFS/eMMC assumptions and SMBIOS strings are
not used. `t1101Pkg` keeps only the low-DRAM UEFI layout (FD/stack/heap),
T1101 MMIO ranges, the T1101 UFS node and the stock-DTB framebuffer value
(marked unverified).
