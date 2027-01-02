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

It also stops PrePiMain from relocating the HOB free-top to the fabricated
stack address: the assembly stack remains at PcdPrePiStackBase while the HOB
arena is the UEFI pool.
"""
from pathlib import Path
import sys

MARKER = b"T1101_PREPI_STAGE_DIAG"
ASM_MARKER = b"T1101_ASM_ENTRY_MARK"

C_HELPERS = r'''/* T1101_PREPI_STAGE_DIAG */
STATIC VOID
T1101StageBand (
  IN UINTN   Stage,
  IN UINT32  Color
  )
{
  /* Live LK scanout: 0xFE41A000, 1200x1920 visible, MTK stride 1216 px.
     A8R8G8B8 word 0x00RRGGBB in little-endian memory is B,G,R,X. */
  volatile UINT32  *Fb;
  UINTN             Top;
  UINTN             Y;
  UINTN             X;
  CONST UINTN       Stride = 1216U;
  CONST UINTN       BandHeight = 150U;

  Top = Stage * 170U;
  if ((Top + BandHeight) > 1920U) {
    return;
  }

  Fb = (volatile UINT32 *)(UINTN)0xFE41A000ULL;
  for (Y = 0; Y < BandHeight; Y++) {
    for (X = 0; X < Stride; X++) {
      Fb[(Top + Y) * Stride + X] = Color;
    }
  }

  WriteBackDataCacheRange (
    (VOID *)(UINTN)(0xFE41A000ULL + (Top * Stride * 4U)),
    BandHeight * Stride * 4U
    );
}

STATIC VOID
T1101EarlyFramebufferDiag (
  VOID
  )
{
  volatile UINT32  *Fb;
  UINTN             Y;
  UINTN             X;
  UINT32            Color;

  Fb = (volatile UINT32 *)(UINTN)0xFE41A000ULL;

  for (Y = 0; Y < 1920; Y++) {
    for (X = 0; X < 1216U; X++) {
      if (Y < 160U) {
        Color = 0x00FF0000U; /* red   */
      } else if (Y < 320U) {
        Color = 0x0000FF00U; /* green */
      } else if (Y < 480U) {
        Color = 0x000000FFU; /* blue  */
      } else if (Y < 500U) {
        Color = 0x00FFFFFFU; /* white separator */
      } else {
        Color = ((((X / 64U) + (Y / 64U)) & 1U) != 0) ?
                0x00242428U : 0x00101014U;
      }

      Fb[(Y * 1216U) + X] = Color;
    }
  }

  WriteBackDataCacheRange ((VOID *)(UINTN)0xFE41A000ULL, 1920U * 1216U * 4U);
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
  T1101StageBand (0, 0x00FF0000U); /* C runtime entered: red. */

  SerialPortInitialize ();
  DEBUG ((DEBUG_INFO, "\\nRennsProject SAN I Common UEFI (MediaTek AArch64)\\n"));
'''

OLD_CPU = b'''  ArmEnableBranchPrediction ();

  UefiMemoryBase = FixedPcdGet32 (PcdUefiMemPoolBase);
'''

NEW_CPU = b'''  ArmEnableBranchPrediction ();
  T1101StageBand (1, 0x0000FF00U); /* CPU/watchdog setup done: green. */

  UefiMemoryBase = FixedPcdGet32 (PcdUefiMemPoolBase);
'''

OLD_HOB_DONE = b'''  PrePeiSetHobList (HobList);

  InvalidateDataCacheRange (
'''

NEW_HOB_DONE = b'''  PrePeiSetHobList (HobList);
  T1101StageBand (2, 0x000000FFU); /* HOB arena initialized: blue. */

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
  movz    x1, #0xA000
  movk    x1, #0xFE41, lsl #16
  mov     w2, #0x00FF0000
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
  movz    x7, #0xA000
  movk    x7, #0xFE41, lsl #16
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
