#!/usr/bin/env python3
"""Pack a raw EDK2 FD directly as a gzip Android boot/kernel image.

The proven Mu-Silicium T1101 image is the raw FD gzipped at Android boot
offset 4096 with no extra BootShim. This helper reproduces that delivery
format for a SAN-generated FD, while reusing the already-validated Android
boot v4 header from a SAN image. It only changes kernel_size and replaces
the kernel payload; it does not add ramdisk/dtb/signature data.
"""
from __future__ import annotations

import argparse
import gzip
import hashlib
import struct
import sys
from pathlib import Path

PAGE_SIZE = 4096


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--fd", required=True, type=Path)
    ap.add_argument("--template", required=True, type=Path)
    ap.add_argument("--out", required=True, type=Path)
    args = ap.parse_args()

    fd = args.fd.read_bytes()
    template = bytearray(args.template.read_bytes())
    if template[:8] != b"ANDROID!":
        print("template is not an Android boot image", file=sys.stderr)
        return 2
    if struct.unpack_from("<I", template, 40)[0] != 4:
        print("template header version is not 4", file=sys.stderr)
        return 2
    if fd[0x28:0x2C] != b"_FVH":
        print(f"FD missing _FVH signature at 0x28 (got {fd[0x28:0x2C]!r})", file=sys.stderr)
        return 2

    kernel = gzip.compress(fd, compresslevel=9, mtime=0)
    struct.pack_into("<I", template, 8, len(kernel))

    pad = (-len(kernel)) % PAGE_SIZE
    image = bytes(template[:PAGE_SIZE]) + kernel + (b"\0" * pad)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(image)
    digest = hashlib.sha256(image).hexdigest()
    print(f"raw-FD Android boot image: {args.out}")
    print(f"  fd={len(fd)} kernel.gz={len(kernel)} image={len(image)} sha256={digest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
