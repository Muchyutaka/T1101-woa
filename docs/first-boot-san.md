# SAN UEFI — RAM boot test (T1101)

Boots a test image from RAM **once**. **Nothing is flashed or written to UFS.**
ROM 2 (`r2_*` while Main is active), calibration data, and low-level firmware
are never touched.

In every command below, replace `/path/to/SAN-t1101.img` with the full location
where you saved the file on your PC (for example `~/Downloads/SAN-t1101.img`).

## 1. Check the tablet

```bash
fastboot devices
fastboot oem rom list
```

**Continue only if `Main / ROM 1` is active.** If it is unclear, stop and send
the output. Never write to `r2_*` partitions.

## 2. Check the image

Download artifact `t1101-san-uefi-untested` from GitHub Actions run
`53248479414` (`san-uefi` branch, commits `69b69fd` + `d078d8e`), then check:

```bash
sha256sum /path/to/SAN-t1101.img
stat -c %s /path/to/SAN-t1101.img
```

Expected:

- Size: `761856` bytes
- SHA-256: `f349c2a184d6a33ddc3f090c1b8c12acca9c57d9b530dc550a4cb8df30783c98`

This build includes SimpleFb GOP and the read-only T1101 UFS Block I/O driver
(LUN 2 data LUN only; writes are blocked in this UEFI stage).

## 3. Boot from RAM

```bash
fastboot boot /path/to/SAN-t1101.img
```

Do **not** use `fastboot flash`. If you get an error, stop and send the exact
message.

## 4. What this build does with storage

The UEFI storage driver is **read-only on purpose** during bring-up. It reuses
LK's active UFS link, probes LUN 0–7, and publishes one Block I/O handle for
the verified ~238 GiB **LUN 2** data LUN. The 4 MiB UFS boot LUs 0/1 are not
exposed to the partition scanner, and every UEFI write request returns
`EFI_WRITE_PROTECTED`. This does not write-protect the UFS chip or Android;
later Windows deployment uses the separate Windows UFS driver and SAN_I_Tools.

## 5. What you should see

- SAN I setup UI / shell showing `TECNO MegaPad 11`, maintainer `Muchyutaka`.
- Early console/UFS lines such as:
  `T1101 UFS LUN2 DATA-READ-ONLY block=4096 last_lba=...` and PartitionDxe
  messages for the GPT partitions.
- `Failed to Find an Operating System!` can still appear — Android is not an
  EFI-bootable OS and no EFI loader has been installed yet.
- From the Built-in Shell (`F2` / BOOT menu), `map -r` should list the UFS
  block device and any FAT `FSx:` ESP partitions; `ls FSx:` is read-only.
- Hold Power ~10 s (or `fastboot reboot`) to return to Android.

## 6. Send back

- Photo(s) of the screen, especially the `T1101 UFS` lines and `map -r`.
  A black screen is useful too: note if the backlight is on.
- Exact output of `fastboot oem rom list` and `fastboot boot`.
