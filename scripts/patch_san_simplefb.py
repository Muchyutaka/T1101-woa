#!/usr/bin/env python3
"""Patch SAN_UEFI SimpleFbDxe for the T1101 framebuffer.

Two board-specific, source-only fixes:

1. T1101's live framebuffer is 1200x1920 BGRX with a 32-pixel aligned stride
   (1216 px / 4864 B). Stock SimpleFbDxe assumes width*4 (4800 B).
2. The stock driver clears ``PcdMipiFrameBufferLayers + 1`` buffers. MT6789
   sets that PCD to 3, so it clears four pitch=width buffers. The T1101 LK
   framebuffer mblock (0xFE41A000, 0x1BDD000 bytes) holds one scanout and
   four clears run past the mapped reserved region into unmapped DRAM, which
   can abort before GOP/console appears. Clear exactly one stride-aware
   framebuffer.

Idempotent: each replacement is guarded by its own marker.
"""
from pathlib import Path
import sys

STRIDE_MARKER = b"T1101_STRIDE_ALIGN32"
LAYER_MARKER = b"T1101_FB_SINGLE_LAYER"


def apply_once(data: bytes, old: bytes, new: bytes, eol: bytes, label: str) -> bytes:
    old_e = old.replace(b"\n", eol)
    new_e = new.replace(b"\n", eol)
    if new_e in data or (b"T1101_" in new and new.split(b"*/", 1)[0] in data):
        print(f"already patched: {label}")
        return data
    if old_e not in data:
        raise SystemExit(f"could not find expected SimpleFb block for {label}: {old[:70]!r}")
    print(f"patched: {label}")
    return data.replace(old_e, new_e, 1)


def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <SimpleFbDxe.c>", file=sys.stderr)
        return 2
    path = Path(sys.argv[1])
    data = path.read_bytes()
    eol = b"\r\n" if b"\r\n" in data else b"\n"

    if STRIDE_MARKER not in data:
        data = apply_once(
            data,
            b"  UINT32               LineLength = MipiFrameBufferWidth * VNBYTES(VIDEO_BPP32);",
            b"  UINT32               PitchPixels = ((MipiFrameBufferWidth + 31) & ~31u); /* T1101_STRIDE_ALIGN32 */"
            + eol
            + b"  UINT32               LineLength = PitchPixels * VNBYTES(VIDEO_BPP32);",
            eol,
            "32-pixel aligned stride",
        )
        data = apply_once(
            data,
            b"  mDisplay.Mode->Info->PixelsPerScanLine = MipiFrameBufferWidth;",
            b"  mDisplay.Mode->Info->PixelsPerScanLine = PitchPixels; /* T1101_STRIDE_ALIGN32 */",
            eol,
            "GOP PixelsPerScanLine",
        )
    else:
        print("stride patch already present")

    if LAYER_MARKER not in data:
        old_loop = (
            b"  for (UINT32 i = 0; i <= MipiFrameBufferLayers; i++) {"
            + eol
            + b"    ZeroMem((void *)(FrameBufferAddress + (FrameBufferSize * i)), FrameBufferSize);"
            + eol
            + b"  }"
        )
        new_loop = (
            b"  /* T1101_FB_SINGLE_LAYER: the LK mblock contains one scanout; do not"
            + eol
            + b"     clear PcdMipiFrameBufferLayers+1 buffers past its reserved size. */"
            + eol
            + b"  ZeroMem((VOID *)(UINTN)FrameBufferAddress, FrameBufferSize);"
        )
        data = apply_once(data, old_loop, new_loop, eol, "single framebuffer clear")
    else:
        print("single-layer patch already present")

    path.write_bytes(data)
    print(f"SimpleFb T1101 patches applied: {path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
