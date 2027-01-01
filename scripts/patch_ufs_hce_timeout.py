#!/usr/bin/env python3
"""Extend EDK2 UFS HCE enable/disable waits from 3 s to 15 s on T1101.

The pinned UFS_TIMEOUT is 3 s. MediaTek T1101 after a UFS device reset can
take longer than 3 s to clear/reassert HCE; EDK2 maps that wait failure to
EFI_DEVICE_ERROR. This source-only patch is idempotent.
"""
from pathlib import Path
import re
import sys

MARKER = b"T1101_HCE_TIMEOUT"

def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <UfsPassThruHci.c>", file=sys.stderr)
        return 2
    path = Path(sys.argv[1])
    data = path.read_bytes()
    if MARKER in data:
        print(f"HCE timeout already extended: {path}")
        return 0

    pattern = re.compile(
        rb"(UfsWaitMemSet \(Private, UFS_HC_ENABLE_OFFSET,[^\r\n]*?)UFS_TIMEOUT(\))"
    )
    new_data, count = pattern.subn(
        lambda m: m.group(1) + b"(UFS_TIMEOUT * 5) /* T1101_HCE_TIMEOUT: 15s */" + m.group(2),
        data,
    )
    if count < 1:
        print("could not find UFS HCE waits", file=sys.stderr)
        return 1
    path.write_bytes(new_data)
    print(f"extended {count} UFS HCE waits to 15 s in {path}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
