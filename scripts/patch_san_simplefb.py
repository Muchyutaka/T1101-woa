#!/usr/bin/env python3
"""Patch SAN_UEFI SimpleFbDxe to use MTK 32-pixel aligned stride on T1101.

T1101's live framebuffer is 1200x1920 BGRX with 32-pixel aligned stride
(1216 px / 4864 B). The stock SAN SimpleFbDxe assumes width*4 (4800 B).
Source-only, idempotent.
"""
from pathlib import Path
import sys

MARKER = b"T1101_STRIDE_ALIGN32"

def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <SimpleFbDxe.c>", file=sys.stderr)
        return 2
    path = Path(sys.argv[1])
    data = path.read_bytes()
    if MARKER in data:
        print(f"SAN SimpleFb stride patch already present: {path}")
        return 0

    eol = b"\r\n" if b"\r\n" in data else b"\n"
    repls = [
        (
            b"  UINT32               LineLength = MipiFrameBufferWidth * VNBYTES(VIDEO_BPP32);",
            b"  UINT32               PitchPixels = ((MipiFrameBufferWidth + 31) & ~31u); /* T1101_STRIDE_ALIGN32 */"
            + eol
            + b"  UINT32               LineLength = PitchPixels * VNBYTES(VIDEO_BPP32);",
        ),
        (
            b"  mDisplay.Mode->Info->PixelsPerScanLine = MipiFrameBufferWidth;",
            b"  mDisplay.Mode->Info->PixelsPerScanLine = PitchPixels;",
        ),
    ]
    for old, new in repls:
        old_e = old.replace(b"\n", eol)
        new_e = new.replace(b"\n", eol)
        if old_e not in data:
            print(f"could not find expected SimpleFb line: {old[:60]!r}", file=sys.stderr)
            return 1
        data = data.replace(old_e, new_e, 1)

    path.write_bytes(data)
    print(f"patched SAN SimpleFb stride alignment in {path}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
