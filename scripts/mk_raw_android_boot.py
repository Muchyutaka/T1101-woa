#!/usr/bin/env python3
"""Pack a raw EDK2 FD as a T1101-compatible Android boot v4 image.

The proven Mu-Silicium T1101 image is not a header-only FD wrapper.  It uses
the standard AOSP/mkbootimg v4 layout with:

* gzip-compressed raw FD as the kernel at page 4096;
* a 5-byte ``dummy`` ramdisk;
* a 4096-byte v4 boot-signature section (all zero when unsigned).

Reproducing that complete layout matters because MediaTek LK parses the
ramdisk/signature sizes while preparing a ``fastboot boot`` image.  This
helper intentionally writes only RAM-boot image contents; it never flashes
or touches a device.
"""
from __future__ import annotations

import argparse
import gzip
import hashlib
import struct
import sys
from pathlib import Path

PAGE_SIZE = 4096
HEADER_SIZE = 1584
HEADER_VERSION = 4
SIGNATURE_SIZE = 4096
DUMMY_RAMDISK = b"dummy"
CMDLINE_SIZE = 1536


def padded(data: bytes) -> bytes:
    return data + (b"\0" * ((-len(data)) % PAGE_SIZE))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--fd", required=True, type=Path)
    ap.add_argument("--template", type=Path,
                    help="Optional Android image whose first header page seeds "
                         "the output header. All layout fields are rewritten.")
    ap.add_argument("--out", required=True, type=Path)
    args = ap.parse_args()

    fd = args.fd.read_bytes()
    if fd[0x28:0x2C] != b"_FVH":
        print(f"FD missing _FVH signature at 0x28 (got {fd[0x28:0x2C]!r})",
              file=sys.stderr)
        return 2

    if args.template is not None:
        template = args.template.read_bytes()
        if template[:8] != b"ANDROID!":
            print("template is not an Android boot image", file=sys.stderr)
            return 2
        if struct.unpack_from("<I", template, 40)[0] != HEADER_VERSION:
            print("template header version is not 4", file=sys.stderr)
            return 2
        header = bytearray(template[:PAGE_SIZE])
    else:
        header = bytearray(PAGE_SIZE)
        header[0:8] = b"ANDROID!"

    kernel = gzip.compress(fd, compresslevel=9, mtime=0)

    # boot_img_hdr_v4 fields.  See AOSP system/tools/mkbootimg/bootimg.h.
    struct.pack_into("<I", header, 8, len(kernel))
    struct.pack_into("<I", header, 12, len(DUMMY_RAMDISK))
    struct.pack_into("<I", header, 16, 0)              # os_version
    struct.pack_into("<I", header, 20, HEADER_SIZE)
    struct.pack_into("<4I", header, 24, 0, 0, 0, 0)  # reserved
    struct.pack_into("<I", header, 40, HEADER_VERSION)
    header[44:44 + CMDLINE_SIZE] = b"\0" * CMDLINE_SIZE
    struct.pack_into("<I", header, 44 + CMDLINE_SIZE, SIGNATURE_SIZE)
    if HEADER_SIZE != 44 + CMDLINE_SIZE + 4:
        raise AssertionError("Android v4 header layout changed")

    image = bytes(header)
    image += padded(kernel)
    image += padded(DUMMY_RAMDISK)
    image += padded(b"\0" * SIGNATURE_SIZE)

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(image)
    digest = hashlib.sha256(image).hexdigest()
    print(f"raw-FD Android boot image: {args.out}")
    print(
        f"  fd={len(fd)} kernel.gz={len(kernel)} "
        f"ramdisk={len(DUMMY_RAMDISK)} signature={SIGNATURE_SIZE} "
        f"image={len(image)} sha256={digest}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
