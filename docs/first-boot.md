# First boot (RAM test only — nothing is flashed)

**Do this first: copy your ROM 2 files to a PC.** ROM 2 is your data and this
test is designed not to touch it, but no one should do UEFI work without an
off-device copy. Boot ROM 2, then copy `/sdcard` (photos, documents, anything
you care about) over USB/MTP. Stop here until that copy exists.

Then, and only then:

## 0. What this test does

`fastboot boot` sends a boot image over USB and starts it **from RAM, once**.
Nothing is written to storage (UFS). If the image hangs, hold Power to reboot back into
Morpheus/Android. ROM 2 and the partition table are not touched.

Do **not** use `fastboot flash`, `fastboot -w`, `fastboot erase`,
`oem rom wipe`, `oem rom erase`, `oem rom select` (unless switching to Main via
the Morpheus menu is needed), SP Flash Tool, or any full-stock restore.
A full stock restore replaces the partition table and Morpheus and can destroy
ROM 2. Details at the end.

## 1. Make sure Main (ROM 1) is active

Boot the tablet into **fastboot** (Morpheus menu → Fastboot, or Power+Volume
keys), connect USB, then run:

```bash
fastboot devices                     # exactly one device
fastboot oem rom list                # Morpheus ROM list, read-only
```

The list must clearly show **Main (ROM 1) as active**. On Morpheus 2.x the
line looks like `1: Main, active` (your build may print it slightly
differently).

- If Main is not active: stop, switch to Main in the Morpheus menu (not with
  `oem rom select`), reboot to fastboot and repeat.
- If `oem rom list` does not work on your Morpheus build, or you cannot tell
  which ROM is active: **stop and tell me** what it printed. Do not continue.

Optional, read-only, confirms the tables look sane:

```bash
fastboot oem rom check
fastboot oem rom info 1
fastboot oem rom info 2
```

While Main is active, ROM 2 must appear as `r2_*` (e.g. `r2_boot`,
`r2_userdata`). Do not write anything to those names, ever.

## 2. Verify the image you downloaded

```bash
sha256sum -c Mu-t1101.img.sha256
stat -c %s Mu-t1101.img      # must be <= 67108864 (64 MiB)
```

## 3. Boot it from RAM

```bash
fastboot boot Mu-t1101.img
```

`fastboot boot` with Android boot header v3/v4 is provided by Morpheus
("Starts Android with that boot image from RAM, once. Nothing is flashed.").
If your fastboot/Morpheus build rejects the command, **stop** and send the
exact error. Do not fall back to `fastboot flash boot_a` for this test.

Expected on success (this is a Mu-Silicium DEBUG build):

1. Black screen briefly, then readable Mu-Silicium DEBUG text starting with
   `Project Silicium for TECNO MegaPad 11` and `T1101 FB region: ...`, followed
   by the UEFI boot manager / setup menu at 1200×1920. The DEBUG text is drawn
   directly to the framebuffer; the `T1101 FB ...` line reports the live OVL
   address/pitch values. The DEBUG build is slow and inserts a delay on each
   newline; leave it connected for up to two minutes before forcing a reboot.
2. Power button should act as ENTER (MT6366 PMIC power key, verified in the
   stock DTB). Volume up and volume down are disabled: their key codes are not
   known from the stock DTB (see `docs/hardware.md`).
3. The tablet restarts by holding Power. Nothing was written.

Possible outcomes to report:

| What you see | Meaning |
|---|---|
| Text/menu on screen, Power works | Success for this stage; send a photo |
| Logo/BDS then `Failed to Find an Operating System!` | **Expected for the current image:** UEFI works, but no UFS/USB storage driver is present, so no EFI system partition/file system is available |
| Readable DEBUG text but no menu | GOP/BDS issue after early framebuffer console; photograph the last lines |
| Backlight on, but text is diagonal/sheared/repeated | Stride mismatch; photograph the `T1101 FB ...` line so the raw pitch can be read |
| Readable `Project Silicium` header, then `... not page aligned` / `Failed to Configure MMU` | A memory-map region length/address violates ArmMmuLib alignment; send the exact region start/length |
| Backlight on, garbled top-only shape | Framebuffer stride/alpha/address mismatch; fixed in build `f2a892a` by using OVL pitch `0x44` |
| Backlight/panel stays black, no text | Framebuffer base or DRAM layout assumption is wrong (LK may place the fb at runtime) |
| Hangs immediately, no backlight | Very early failure (FD load / memory map / EL) |
| Reboot loop | Same; stop after 3 attempts, no new evidence |

**Stop after three failed attempts** and send the logs; do not keep flashing.

## 4. What to send back

- Photo(s) of the screen (even a black screen is useful: note whether the
  backlight is on).
- Full terminal output of `fastboot oem rom list` and
  `fastboot oem rom info 1` / `info 2`.
- The exact commands you ran and what `fastboot boot` printed.
- Anything unusual: how long it stayed on, whether it got hot, whether
  buttons responded.

## 5. If `fastboot boot` is unsupported

Do not flash. Send the `fastboot boot` error and the Morpheus version
(`fastboot oem morpheus version`). The next test method will be decided from
that, still with `boot_a` only and Main active, after a verified
`m2_boot`/`boot_a` rollback backup exists.

## 6. Rollback / getting back to stock

Nothing is flashed in this test, so rollback is just a reboot:

- Hold Power ~10 s, or `fastboot reboot`, and Morpheus starts your active ROM.
- If you ever flash a boot image later: restore the saved stock boot from Main
  with `fastboot flash boot_a <backup>.img`. Keep that backup off-device.

A true stock restore (SP Flash Tool / full scatter flash) rewrites the
partition table and the bootloader, **replacing Morpheus and erasing the split
and ROM 2's data**. It is not part of this test. If it is ever needed, it must
be done with the exact T1101 package and after backing up ROM 2, and I will
document it separately with that warning.

## 7. Unknowns this test is checking

- Framebuffer base, vram size and stride: the static DTB values
  `0x7E605000` / `0x01BE0000` are placeholder data. Current builds read the
  live OVL/RDMA registers and FDT, but those runtime values have not yet been
  confirmed from a readable screen. The expected aligned stride is 1216 px /
  4864 B; the raw `T1101 FB ...` line will verify it.
- DRAM/TEE layout: the low 64 MiB UEFI heap has no overlap with any address
  named in the stock DTB, but TEE/BL31 carveouts are not listed in the DTB.
- Actual exception level (EL1/EL2) and whether GenieZone blocks SMP later.
- Volume-up/down key mapping (kp@10010000 exists but has no hw-map in the DTB).
- Whether LK's `fastboot boot` on this Morpheus port accepts Mu-Silicium's
  v4/gzip payload.
- This image has no storage driver (UFS is not driven yet); storage access is
  a later stage.
