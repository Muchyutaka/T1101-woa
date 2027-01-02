#!/usr/bin/env python3
"""Insert an early T1101 framebuffer paint into SAN_UEFI PrePi.

This is a bring-up diagnostic only. After MemoryPeim() enables the MMU with
the T1101 framebuffer mapped non-cacheable, PrePi fills the 1216x1920 stride
framebuffer with obvious colored bands. The pattern persists if DXE later
hangs before a GOP driver clears the screen, letting the owner distinguish:

  * pattern visible  -> BootShim + PrePi memory/MMU reached; fault is later
  * fastboot text remains / no pattern -> SAN hung before/inside MemoryPeim

The write is to the verified LK framebuffer reservation only; it does not
touch storage. Source-only and idempotent.
"""
from pathlib import Path
import sys

MARKER = b"T1101_PREPI_FB_DIAG"

FUNC = r'''STATIC VOID
T1101EarlyFramebufferDiag (
  VOID
  )
{
  /* T1101_PREPI_FB_DIAG: live LK scanout 0xFE41A000, 1200x1920 visible,
     MTK 32-pixel aligned stride = 1216 pixels. Memory format B,G,R,X. */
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
        /* Dark checkerboard so stride/shear is obvious. */
        Color = ((((X / 64U) + (Y / 64U)) & 1U) != 0) ? 0x00242428U : 0x00101014U;
      }
      Fb[(Y * 1216U) + X] = Color;
    }
  }
}

'''

CALL_OLD = b"  Status = MemoryPeim (UefiMemoryBase, UefiMemorySize);\n  ASSERT_EFI_ERROR (Status);\n"
CALL_NEW = CALL_OLD + b"\n  T1101EarlyFramebufferDiag (); /* T1101_PREPI_FB_DIAG */\n"


def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <PrePi.c>", file=sys.stderr)
        return 2
    path = Path(sys.argv[1])
    data = path.read_bytes()
    if MARKER in data:
        print(f"PrePi framebuffer diagnostic already present: {path}")
        return 0

    eol = b"\r\n" if b"\r\n" in data else b"\n"
    func_b = FUNC.replace("\n", "\r\n" if eol == b"\r\n" else "\n").encode("ascii")
    call_old = CALL_OLD.replace(b"\n", eol)
    call_new = CALL_NEW.replace(b"\n", eol)

    anchor = b"STATIC VOID\r\nPrePiMain (" if eol == b"\r\n" else b"STATIC VOID\nPrePiMain ("
    if anchor not in data:
        print("could not find PrePiMain anchor", file=sys.stderr)
        return 1
    if call_old not in data:
        print("could not find MemoryPeim call block", file=sys.stderr)
        return 1

    data = data.replace(anchor, func_b + anchor, 1)
    data = data.replace(call_old, call_new, 1)
    path.write_bytes(data)
    print(f"inserted T1101 early framebuffer diagnostic into {path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
