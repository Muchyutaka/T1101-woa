#!/usr/bin/env python3
"""Give SAN_UEFI SEC/PrePi 4 KiB ELF/PE section alignment.

EDK2 links SEC modules with *_AARCH64_DLINK_XIPFLAGS, which upstream tools_def
sets to '-z common-page-size=0x20'. GenFw then tries to convert ADRP relocations
into ADR and fails on SanCommonPrePi (> 1 MiB):
  "due to its size (> 1 MB), this module requires 4 KB section alignment."
This source-only idempotent patch overrides SEC XIPFLAGS in the generated DSC
so lld emits 4 KiB-aligned ELF/PE sections.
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
        + b'        "  *_*_AARCH64_DLINK_XIPFLAGS = -z max-page-size=0x1000 -z common-page-size=0x1000 # T1101_PREPI_4K_ALIGN",' + eol
        + b'        "",' + eol
        + b'        "[LibraryClasses.common]",'
    )
    if old not in data:
        print("could not find SAN codegen [BuildOptions.common] block", file=sys.stderr)
        return 1
    path.write_bytes(data.replace(old, new, 1))
    print(f"patched SAN SEC XIPFLAGS 4 KiB alignment in {path}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
