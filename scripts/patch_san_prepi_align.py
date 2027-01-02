#!/usr/bin/env python3
"""Give SAN_UEFI SEC/PrePi 4 KiB ELF/PE section alignment.

GenFw converts ADRP relocations to ADR when PE section alignment < 4 KiB;
SanCommonPrePi exceeds 1 MiB, so that conversion fails with:
  "due to its size (> 1 MB), this module requires 4 KB section alignment."
The upstream DSC grants 4 KiB alignment only to DXE_CORE/DXE_DRIVER/etc,
not to SEC. This source-only idempotent patch adds a SEC-scoped linker flag
with -z max-page-size=0x1000 so lld emits 4 KiB-aligned ELF sections.
"""
from pathlib import Path
import sys

MARKER = b"T1101_PREPI_4K_ALIGN"

def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <tools/san_codegen.py>", file=sys.stderr)
        return 2
    path = Path(sys.argv[1])
    data = path.read_bytes()
    if MARKER in data:
        print(f"PrePi alignment patch already present: {path}")
        return 0

    eol = b"\r\n" if b"\r\n" in data else b"\n"
    old = (
        b'        "[BuildOptions.common]",' + eol
        + b'        f"  GCC:*_*_*_CC_FLAGS = {\' \'.join(extra_cc_flags)}",' + eol
        + b'        "",' + eol
        + b'        "[LibraryClasses.common]",'
    )
    new = (
        b'        "[BuildOptions.common]",' + eol
        + b'        f"  GCC:*_*_*_CC_FLAGS = {\' \'.join(extra_cc_flags)}",' + eol
        + b'        "",' + eol
        + b'        "[BuildOptions.common.EDKII.SEC]",' + eol
        + b'        "  *_*_*_DLINK_FLAGS = -z max-page-size=0x1000 -z common-page-size=0x1000 # T1101_PREPI_4K_ALIGN",' + eol
        + b'        "",' + eol
        + b'        "[LibraryClasses.common]",'
    )
    if old not in data:
        print("could not find SAN codegen [BuildOptions.common] block", file=sys.stderr)
        return 1
    path.write_bytes(data.replace(old, new, 1))
    print(f"patched SAN SEC 4 KiB alignment in {path}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
