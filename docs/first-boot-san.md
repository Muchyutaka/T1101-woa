# SAN_UEFI Stage 1 — RAM test only (nothing is flashed)

> Untested build. Only run this after the ROM 2 off-device backup described in
> [first-boot.md](first-boot.md) exists. The device owner runs every tablet
> command; **no `cd` and no changing folders is needed** — every path below is
> absolute, so these commands work from any directory. No `fastboot flash`,
> `fastboot erase`, `fastboot -w`, or `oem rom` write command is used.

## 1. Check the device and active ROM (do this first)

```bash
fastboot devices
fastboot oem rom list
```

Continue **only** when `fastboot oem rom list` clearly shows **Main / ROM 1** as
active. If it is unclear, stop and send the exact output. While Main is active,
ROM 2 partitions are named `r2_*` and must never be written.

## 2. Verify the SAN image

Download the `t1101-san-uefi-untested` artifact from GitHub Actions run
`53240695246` on branch `san-uefi` to:

```text
/home/yutaka/t1101windows/T1101-woa/out/SAN-t1101.img
```

Then verify from any folder:

```bash
sha256sum /home/yutaka/t1101windows/T1101-woa/out/SAN-t1101.img
stat -c %s /home/yutaka/t1101windows/T1101-woa/out/SAN-t1101.img
```

Expected:

```text
a9605154c9046e7afcc94c2d9758e00d3a4f191443ab381524e87ed9cd312a8a  /home/yutaka/t1101windows/T1101-woa/out/SAN-t1101.img
749568 bytes
```

## 3. Boot from RAM once (absolute path, no `cd`)

```bash
fastboot boot /home/yutaka/t1101windows/T1101-woa/out/SAN-t1101.img
```

If `fastboot boot` returns an error, stop and send the exact error. Do **not**
substitute `fastboot flash`.

What this Stage 1 image contains:

- Pinned `ahsanihlwn/SAN_UEFI` core `c3abd50` (latest `main` at build time),
  Android boot header v4, BootShim, SAN I Single UI v2, built-in shell,
  SMBIOS identity `TECNO MegaPad 11`, maintainer `Muchyutaka`.
- T1101-verified static memory map (8 GiB RAM, 1200×1920 framebuffer at
  `0xFE41A000`, GOP stride 1216 px via the aligned-stride SimpleFb patch).
- No UFS/Block I/O driver yet (the read-only `UfsProbe` source is committed
  but disabled).

Expected result at this stage: the SAN I UI or shell appears; BDS may report
`Failed to Find an Operating System!` because Android is not an EFI-bootable OS
and SAN Stage 1 has no UFS driver. That is **not** a failure of Stage 1.

Power off/on by holding Power for ~10 s (or `fastboot reboot`) to return to
Morpheus/Android. Nothing was written to storage.

## 4. What to send back

- Photo(s) of the screen (including a black screen: note whether backlight is on).
- Full terminal output of `fastboot devices`, `fastboot oem rom list`, and
  `fastboot boot /home/yutaka/t1101windows/T1101-woa/out/SAN-t1101.img`.
- Whether the SAN I UI / shell / Setup screen appears and whether Power works.
