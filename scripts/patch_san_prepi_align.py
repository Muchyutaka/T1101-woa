#!/usr/bin/env python3
"""Add 4 KB PE section alignment to SAN_UEFI SanCorePkg PrePi.

GenFw rejects a SEC module larger than 1 MiB unless its PE sections are
4 KiB aligned. Upstream SAN_UEFI applies -z common-page-size=0x1000 only to
DXE components; this source-only idempotent patch extends it to SEC PrePi.
"""
from pathlib import Path
import sys

MARKER = b"T1101_PREPI_4K_ALIGN"

def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <PrePi.inf>", file=sys.stderr)
        return 2
    path = Path(sys.argv[1])
    data = path.read_bytes()
    if MARKER in data:
        print(f"PrePi alignment patch already present: {path}")
        return 0

    eol = b"\r\n" if b"\r\n" in data else b"\n"
    old = b"[BuildOptions.AARCH64]" + eol + b"  GCC:*_*_*_CC_FLAGS = -Werror -Wno-error=unused-function"
    new = (
        old
        + eol
        + b"  *_*_*_DLINK_FLAGS = -z common-page-size=0x1000 # T1101_PREPI_4K_ALIGN"
    )
    if old not in data:
        print("could not find SAN PrePi BuildOptions.AARCH64", file=sys.stderr)
        return 1
    path.write_bytes(data.replace(old, new, 1))
    print(f"patched SAN PrePi 4 KiB alignment in {path}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
