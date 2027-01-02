# SAN UEFI — RAM boot test (T1101)

Boots a test image from RAM **once**. **Nothing is flashed or written to UFS.**
ROM 2 (`r2_*` while Main is active), calibration data, and low-level firmware
are never touched.

**No `cd`:** in every command below, replace `/path/to/SAN-t1101.img` with the
full location where you saved the file on your PC (for example
`~/Downloads/SAN-t1101.img`).

## 1. Check the tablet

```bash
fastboot devices
fastboot oem rom list
```

**Continue only if `Main / ROM 1` is active.** If it is unclear, stop and send
the output. Never write to `r2_*` partitions.

## 2. Check the image

Download artifact `t1101-san-uefi-untested` from GitHub Actions run
`53240695246` (`san-uefi` branch), then check:

```bash
sha256sum /path/to/SAN-t1101.img
stat -c %s /path/to/SAN-t1101.img
```

Expected:

- Size: `749568` bytes
- SHA-256: `a9605154c9046e7afcc94c2d9758e00d3a4f191443ab381524e87ed9cd312a8a`

## 3. Boot from RAM

```bash
fastboot boot /path/to/SAN-t1101.img
```

Do **not** use `fastboot flash`. If you get an error, stop and send the exact
message.

## 4. What you should see

- SAN I setup UI / shell showing `TECNO MegaPad 11`, maintainer `Muchyutaka`.
- `Failed to Find an Operating System!` is **expected** — Stage 1 has no UFS
  driver yet, and Android is not an EFI-bootable OS.
- Hold Power ~10 s (or `fastboot reboot`) to return to Android.

## 5. Send back

- Photo of the screen (a black screen is useful too: note if the backlight is on).
- Exact output of `fastboot oem rom list` and `fastboot boot`.
