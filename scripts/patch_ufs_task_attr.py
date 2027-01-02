#!/usr/bin/env python3
"""Use SIMPLE UFS task attribute instead of EDK2's hard-coded ORDERED.

MT6789/MT6899 UFS targets can reject ORDERED commands with a UPIU Target
Failure. Linux ufshcd and the Windows storufs path use SIMPLE (00b), so do
the same here. Source-only and idempotent.
"""
from pathlib import Path
import sys

MARKER = b"T1101_TASK_SIMPLE"

def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <UfsPassThruHci.c>", file=sys.stderr)
        return 2
    path = Path(sys.argv[1])
    data = path.read_bytes()
    if MARKER in data:
        print(f"UFS task attribute already SIMPLE: {path}")
        return 0

    old = (
        b"  //\n"
        b"  // Task attribute is hard-coded to Ordered.\n"
        b"  //\n"
        b"  if (DataDirection == UfsDataIn) {\n"
        b"    Flags = BIT0 | BIT6;\n"
        b"  } else if (DataDirection == UfsDataOut) {\n"
        b"    Flags = BIT0 | BIT5;\n"
        b"  } else {\n"
        b"    Flags = BIT0;\n"
        b"  }\n"
    )
    new = (
        b"  //\n"
        b"  // T1101_TASK_SIMPLE: use SIMPLE task attribute (00b), matching\n"
        b"  // Linux ufshcd and Windows storufs.sys. UFS targets can reject\n"
        b"  // ORDERED (BIT0) commands with UPIU Target Failure.\n"
        b"  //\n"
        b"  if (DataDirection == UfsDataIn) {\n"
        b"    Flags = BIT6;\n"
        b"  } else if (DataDirection == UfsDataOut) {\n"
        b"    Flags = BIT5;\n"
        b"  } else {\n"
        b"    Flags = 0;\n"
        b"  }\n"
    )
    if old not in data:
        print("could not find UfsInitCommandUpiu Ordered task attribute", file=sys.stderr)
        return 1
    path.write_bytes(data.replace(old, new, 1))
    print(f"switched UFS task attribute to SIMPLE in {path}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
