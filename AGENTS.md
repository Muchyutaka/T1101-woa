# Agent / contribution rules for T1101-woa

This file is the durable rule set for AI agents and contributors. It supersedes
earlier temporary or overly absolute instructions that conflict with it.

## 1. Device safety invariants — do not relax

These rules prevent bricking or permanent data/calibration loss:

1. The device owner runs all commands on the tablet. Agents provide commands,
   code, and analysis; agents do not claim to have run device commands.
2. Before every hardware test, the test guide must start with:

   ```bash
   fastboot devices
   fastboot oem rom list
   ```

   Continue only when **Main / ROM 1** is clearly active. If the active ROM is
   unclear, stop and ask for the output.
3. During UEFI bring-up, use RAM-only boot:

   ```bash
   fastboot boot Mu-t1101.img
   ```

   Do not substitute `fastboot flash` for a RAM-boot test.
4. Never write, erase, format, or restore **ROM 2** or its data. While Main is
   active, ROM 2 partitions are named `r2_*`; while ROM 2 is active, Main
   partitions are named `m2_*`. The device owner has stated that **Main's own
   OS/app/user data is disposable** and does not need to be preserved; this
   does not extend to ROM 2, shared calibration data, or low-level firmware.
5. Do not flash or erase low-level/firmware/shared partitions such as
   `preloader`, `lk`, `tee`, `gz`, `vbmeta`, `nvram`, `nvdata`, `proinfo`,
   `persist`, `protect1`, `protect2`, the partition table, or Morpheus metadata
   unless a separate, explicit recovery plan exists and the device owner has
   approved it. Main OS partitions such as `boot`, `super`, and Main `userdata`
   may be replaced for Windows deployment once the partition layout and exact
   commands are documented.
6. Do not run `fastboot -w`, `fastboot erase`, `oem rom wipe`, `oem rom erase`,
   SP Flash Tool format-all, or full-stock restore as part of normal bring-up.
7. Never commit stock ROM contents, extracted proprietary blobs, dumps,
   serials, IMEI/MEID, MAC addresses, keys, credentials, or personal data to
   this public repository.

## 2. Development freedom — earlier restrictions relaxed

The following are **not** absolute restrictions:

- **Web search is allowed and encouraged.** Use official specs, EDK2/Mu
  documentation, Linux/U-Boot source, issue trackers, and same-SoC projects.
- **cpday11-dev/edk2-mt6789 is allowed as a reference.** The earlier rule
  “use upstream Mu-Silicium, not the cpday11 fork” is relaxed to:
  - keep the build base on the pinned upstream `Project-Silicium/Mu-Silicium`;
  - do not switch the whole project to another device's fork;
  - but generic MT6789 storage, USB, clock, PMIC, display-init, or
    firmware-volume code may be studied, adapted, or copied when its license
    permits attribution.
- Other useful references include `mnnoee/u-boot-mtk-g99`, mainline Linux
  MediaTek drivers, EDK2/Mu, and the T1101 stock firmware.
- The temporary “fix the six issues before adding features” rule is complete.
  Storage, USB, ACPI, and Windows-enablement work may proceed in priority order.
- Repeated RAM-boot tests are not inherently harmful. Do not blindly repeat an
  unchanged failing image, but a retry with a new build, diagnostic, cable/port
  change, or captured log is valid.

## 3. Evidence and attribution

Use this evidence hierarchy:

1. **Verified on T1101 hardware or read from T1101 stock firmware/DTB:** primary.
2. **Live register/FDT/memory reads from the T1101:** primary for runtime state.
3. **Same-SoC reference code or public documentation:** secondary; useful for
   generic IP blocks and quirks.
4. **Inference:** allowed, but label it `[I]` and explain the reasoning.
5. **Unknown:** label `[U]`; do not present a guess as a fact.

Board-specific values from another device—panel timings, GPIOs, regulators,
memory carveouts, partition geometry, touch config, or key maps—must not be
copied without T1101 evidence. Generic controller code may be reused.

Retain upstream copyright, SPDX/license headers, and attribution for adapted
code. Do not commit proprietary binaries. The public build must remain
source-driven through GitHub Actions.

## 4. Storage and flashing policy — staged, not permanently forbidden

Storage access is staged:

1. **Current UEFI bring-up:** controller init, LUN enumeration, partition
   discovery, and read-only inspection.
2. **After UFS works:** read-only mounting and file/boot-loader inspection.
3. **Later Windows deployment:** writes, formatting, ESP creation, or partition
   changes to Main's OS/data areas are allowed after:
   - the live UFS/GPT layout is documented;
   - ROM 2 and critical calibration/firmware partitions are protected;
   - the exact commands, target partition names, and rollback are documented;
   - the device owner confirms the destructive command immediately before it is
     run.

   A backup of Main user data is **not** required because the owner has said
   Main data is disposable. A boot/rollback image for Main is still useful, and
   ROM 2 data remains protected.

Flashing is similarly staged:

- RAM boot remains the default test mechanism during UEFI bring-up.
- Flashing Main's UEFI/boot/OS partitions may be considered once UFS and the
  partition layout are understood, with Main active, exact commands, and
  immediate owner confirmation.
- Flashing ROM 2, shared calibration, or low-level firmware remains outside
  normal development.

## 5. Build and reporting

- CI builds the committed source and publishes `Mu-t1101.img` plus `.sha256`.
- Artifacts are “untested” until the device owner reports a hardware result;
  then update `docs/hardware.md` and the README status with the observed result.
- Report new SHA-256, size, commit, what changed, what is verified, and what
  remains unknown after each published test image.
- Prefer small, reviewable commits and keep generated artifacts out of Git.
