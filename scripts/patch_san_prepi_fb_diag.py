#!/usr/bin/env python3
"""Insert stage-by-stage T1101 framebuffer diagnostics into SAN PrePi.

The T1101 has no usable UART capture in this setup.  This patch makes the
screen report how far SAN's SEC/PrePi gets before the existing full color
pattern:

  * assembly red top band  -> LK entered SAN reset code;
  * C red band             -> AArch64 stack/C runtime works;
  * green band             -> watchdog/VFP/EL/cache setup completed;
  * blue band              -> HOB list initialized;
  * full red/green/blue + checkerboard -> MemoryPeim/MMU completed.

The scanout address/pitch are read from the live OVL0/RDMA0 registers, using
the same source as the proven Mu T1101 port.  The hardcoded Android DT frame
buffer is only a fallback; fastboot's LK scanout need not equal the address
reported after Android boots.

It also stops PrePiMain from relocating the HOB free-top to the fabricated
stack address: the assembly stack remains at PcdPrePiStackBase while the HOB
arena is the UEFI pool.
"""
from pathlib import Path
import sys

MARKER = b"T1101_PREPI_STAGE_DIAG"
ASM_MARKER = b"T1101_ASM_ENTRY_MARK"

C_HELPERS = r'''/* T1101_PREPI_STAGE_DIAG */
STATIC UINT64
T1101EarlyFramebufferBase (
  VOID
  )
{
  /* Same live-scanout discovery as the proven Mu T1101 MemoryMap/SimpleFb. */
  UINT32  OvlAddr;
  UINT32  RdmaAddr;

  OvlAddr  = *(volatile UINT32 *)(UINTN)0x14005F40ULL; /* OVL0_L0_ADDR */
  RdmaAddr = *(volatile UINT32 *)(UINTN)0x1400702CULL; /* RDMA0_MEM_ADDR */

  if ((OvlAddr >= 0x40000000U) && (OvlAddr != 0xFFFFFFFFU)) {
    return (UINT64)OvlAddr;
  }

  if ((RdmaAddr >= 0x40000000U) && (RdmaAddr != 0xFFFFFFFFU)) {
    return (UINT64)RdmaAddr;
  }

  /* Android runtime DT value; last-resort fallback. */
  return 0xFE41A000ULL;
}

STATIC UINTN
T1101EarlyPitchBytes (
  VOID
  )
{
  UINT32  Pitch;

  Pitch = (*(volatile UINT32 *)(UINTN)(0x14005044ULL) & 0xFFFFU);
  if ((Pitch >= (1200U * 4U)) && (Pitch <= (1920U * 4U)) &&
      ((Pitch & 0x3U) == 0)) {
    return (UINTN)Pitch;
  }

  return 1216U * 4U; /* MTK 32-pixel aligned 1200x1920 panel. */
}

STATIC VOID
T1101EarlyForceOpaqueOvl (
  VOID
  )
{
  volatile UINT32  *OvlL0Con;
  UINT32            Value;

  /* Match the proven Mu T1101 workaround: clear OVL_CON AEN (bit 8) and set
     constant layer alpha to 0xFF so pixel reserved/alpha bytes cannot make
     the diagnostic transparent. */
  OvlL0Con = (volatile UINT32 *)(UINTN)(0x14005000ULL + 0x030U);
  Value    = *OvlL0Con;
  *OvlL0Con = (Value & ~(UINT32)(1U << 8)) | 0xFFU;
}

STATIC VOID
T1101StageBand (
  IN UINTN   Stage,
  IN UINT32  Color
  )
{
  volatile UINT32  *Row;
  UINT64             FbBase;
  UINTN              Pitch;
  UINTN              Top;
  UINTN              Y;
  UINTN              X;
  CONST UINTN        WidthWords = 1200U;
  CONST UINTN        BandHeight = 150U;

  Top = Stage * 170U;
  if ((Top + BandHeight) > 1920U) {
    return;
  }

  T1101EarlyForceOpaqueOvl ();
  FbBase = T1101EarlyFramebufferBase ();
  Pitch  = T1101EarlyPitchBytes ();

  for (Y = 0; Y < BandHeight; Y++) {
    Row = (volatile UINT32 *)(UINTN)(
            FbBase + ((Top + Y) * Pitch)
            );
    for (X = 0; X < WidthWords; X++) {
      Row[X] = Color;
    }
  }

  WriteBackDataCacheRange (
    (VOID *)(UINTN)(FbBase + (Top * Pitch)),
    BandHeight * Pitch
    );
}

STATIC VOID
T1101EarlyFramebufferDiag (
  VOID
  )
{
  volatile UINT32  *Row;
  UINT64             FbBase;
  UINTN              Pitch;
  UINTN              StrideWords;
  UINTN              Y;
  UINTN              X;
  UINT32             Color;

  T1101EarlyForceOpaqueOvl ();
  FbBase      = T1101EarlyFramebufferBase ();
  Pitch       = T1101EarlyPitchBytes ();
  StrideWords = Pitch / 4U;
  if ((StrideWords < 1200U) || (StrideWords > 2048U)) {
    StrideWords = 1216U;
  }

  for (Y = 0; Y < 1920U; Y++) {
    Row = (volatile UINT32 *)(UINTN)(FbBase + (Y * Pitch));
    for (X = 0; X < StrideWords; X++) {
      if (Y < 160U) {
        Color = 0xFFFF0000U; /* red   */
      } else if (Y < 320U) {
        Color = 0xFF00FF00U; /* green */
      } else if (Y < 480U) {
        Color = 0xFF0000FFU; /* blue  */
      } else if (Y < 500U) {
        Color = 0xFFFFFFFFU; /* white separator */
      } else {
        Color = ((((X / 64U) + (Y / 64U)) & 1U) != 0) ?
                0xFF242428U : 0xFF101014U;
      }

      Row[X] = Color;
    }
  }

  WriteBackDataCacheRange ((VOID *)(UINTN)FbBase, 1920U * Pitch);
}

'''

OLD_HOB = b'''  UefiMemoryBase = FixedPcdGet32 (PcdUefiMemPoolBase);
  UefiMemorySize = FixedPcdGet32 (PcdUefiMemPoolSize);
  StackBase      = (VOID *)(UINTN)(UefiMemoryBase + UefiMemorySize - StackSize);

  HobList = HobConstructor (
              (VOID *)(UINTN)UefiMemoryBase,
              (UINTN)UefiMemorySize,
              (VOID *)(UINTN)UefiMemoryBase,
              StackBase
              );
'''

NEW_HOB = b'''  UefiMemoryBase = FixedPcdGet32 (PcdUefiMemPoolBase);
  UefiMemorySize = FixedPcdGet32 (PcdUefiMemPoolSize);

  /* The assembly stack is PcdPrePiStackBase. The HOB arena is the whole
     UEFI pool; do not fabricate a second stack address inside the pool. */
  HobList = HobConstructor (
              (VOID *)(UINTN)UefiMemoryBase,
              (UINTN)UefiMemorySize,
              (VOID *)(UINTN)UefiMemoryBase,
              (VOID *)(UINTN)(UefiMemoryBase + UefiMemorySize)
              );
'''

OLD_C_ENTRY = b'''{
  SerialPortInitialize ();
  DEBUG ((DEBUG_INFO, "\\nRennsProject SAN I Common UEFI (MediaTek AArch64)\\n"));
'''

NEW_C_ENTRY = b'''{
  T1101StageBand (0, 0xFFFF0000U); /* C runtime entered: red. */

  SerialPortInitialize ();
  DEBUG ((DEBUG_INFO, "\\nRennsProject SAN I Common UEFI (MediaTek AArch64)\\n"));
'''

OLD_CPU = b'''  ArmEnableBranchPrediction ();

  UefiMemoryBase = FixedPcdGet32 (PcdUefiMemPoolBase);
'''

NEW_CPU = b'''  ArmEnableBranchPrediction ();
  T1101StageBand (1, 0xFF00FF00U); /* CPU/watchdog setup done: green. */

  UefiMemoryBase = FixedPcdGet32 (PcdUefiMemPoolBase);
'''

OLD_HOB_DONE = b'''  PrePeiSetHobList (HobList);

  InvalidateDataCacheRange (
'''

NEW_HOB_DONE = b'''  PrePeiSetHobList (HobList);
  T1101StageBand (2, 0xFF0000FFU); /* HOB arena initialized: blue. */

  InvalidateDataCacheRange (
'''

OLD_MEM_PEIM = b'''  Status = MemoryPeim (UefiMemoryBase, UefiMemorySize);
  ASSERT_EFI_ERROR (Status);
'''

NEW_MEM_PEIM = OLD_MEM_PEIM + b'''
  T1101EarlyFramebufferDiag (); /* Full pattern after MMU/memory init. */
'''

ASM_OLD = b'''_ModuleEntryPoint:
  /* Preserve incoming x0 (LK FDT physical address, if provided) */
  mov     x20, x0

  bl      ASM_PFX (ArmDisableInterrupts)
'''

ASM_NEW = b'''_ModuleEntryPoint:
  /* Preserve incoming x0 (LK FDT physical address, if provided) */
  mov     x20, x0

  bl      T1101AsmEntryMark /* T1101_ASM_ENTRY_MARK */

  bl      ASM_PFX (ArmDisableInterrupts)
'''

ASM_ROUTINE = r'''
/* T1101_ASM_ENTRY_MARK: earliest possible visible reset marker. */
.balign 16
T1101AsmEntryMark:
  /* Force OVL0 layer 0 opaque: clear AEN bit 8, set constant alpha 0xFF. */
  movz    x11, #0x5030
  movk    x11, #0x1400, lsl #16
  ldr     w12, [x11]
  bfi     w12, wzr, #8, #1
  orr     w12, w12, #0xFF
  str     w12, [x11]

  /* Read OVL0_L0_ADDR (0x14005F40); fall back to the Android DT FB. */
  movz    x8, #0x5F40
  movk    x8, #0x1400, lsl #16
  ldr     w9, [x8]
  movz    x10, #0x4000, lsl #16
  cmp     w9, w10
  b.hs    4f
  movz    x9, #0xA000
  movk    x9, #0xFE41, lsl #16
4:
  mov     x1, x9
  movz    w2, #0xFFFF, lsl #16 /* opaque A=FF,R=FF,G=0,B=0 */
  movz    x3, #0x3A00       /* 1216 * 120 = 0x23A00 pixels */
  movk    x3, #0x2, lsl #16
1:
  str     w2, [x1], #4
  subs    x3, x3, #1
  b.ne    1b

  /* Clean the painted lines to PoU before SAN disables/invalidates D-cache. */
  mrs     x4, ctr_el0
  ubfx    x4, x4, #16, #4
  mov     x5, #4
  lsl     x5, x5, x4
  sub     x6, x5, #1
  mov     x7, x9
  bic     x7, x7, x6
2:
  dc      cvau, x7
  add     x7, x7, x5
  cmp     x7, x1
  b.lo    2b
  dsb     sy
  ret
'''


def patch_c(path: Path) -> int:
    data = path.read_bytes()
    if MARKER in data:
        print(f"PrePi stage diagnostic already present: {path}")
        return 0

    eol = b"\r\n" if b"\r\n" in data else b"\n"

    def norm(text: str) -> bytes:
        return text.replace("\n", "\r\n" if eol == b"\r\n" else "\n").encode("ascii")

    replacements = [
        (OLD_HOB, NEW_HOB),
        (OLD_C_ENTRY, NEW_C_ENTRY),
        (OLD_CPU, NEW_CPU),
        (OLD_HOB_DONE, NEW_HOB_DONE),
        (OLD_MEM_PEIM, NEW_MEM_PEIM),
    ]
    for old, new in replacements:
        old_b = old.replace(b"\n", eol)
        new_b = new.replace(b"\n", eol)
        if old_b not in data:
            print(f"could not find PrePi anchor:\n{old.decode('ascii', 'replace')[:240]}",
                  file=sys.stderr)
            return 1
        data = data.replace(old_b, new_b, 1)

    anchor = b"STATIC VOID\r\nPrePiMain (" if eol == b"\r\n" else b"STATIC VOID\nPrePiMain ("
    if anchor not in data:
        print("could not find PrePiMain insertion anchor", file=sys.stderr)
        return 1

    helpers = norm(C_HELPERS)
    data = data.replace(anchor, helpers + anchor, 1)
    path.write_bytes(data)
    print(f"inserted T1101 stage diagnostics and HOB/stack fix into {path}")
    return 0


def patch_asm(path: Path) -> int:
    data = path.read_bytes()
    if ASM_MARKER in data:
        print(f"assembly entry marker already present: {path}")
        return 0

    eol = b"\r\n" if b"\r\n" in data else b"\n"
    old = ASM_OLD.replace(b"\n", eol)
    if old not in data:
        print("could not find ModuleEntryPoint assembly anchor", file=sys.stderr)
        return 1

    routine = ASM_ROUTINE.replace("\n", "\r\n" if eol == b"\r\n" else "\n").encode("ascii")
    data = data.replace(old, ASM_NEW.replace(b"\n", eol), 1)
    if not data.endswith(b"\n"):
        data += eol
    data += routine
    path.write_bytes(data)
    print(f"inserted T1101 assembly entry marker into {path}")
    return 0


def main() -> int:
    if len(sys.argv) not in (2, 3):
        print(f"usage: {sys.argv[0]} <PrePi.c> [ModuleEntryPoint.S]", file=sys.stderr)
        return 2

    rc = patch_c(Path(sys.argv[1]))
    if rc != 0:
        return rc
    if len(sys.argv) == 3:
        rc = patch_asm(Path(sys.argv[2]))
    return rc


if __name__ == "__main__":
    raise SystemExit(main())
