#!/usr/bin/env python3
"""Insert a compact SCSI sense-data dump into Mu_Basecore ScsiDisk.c.

The pinned EDK2/Mu ScsiDisk driver logs "Check Condition" but does not print
the sense key / ASC / ASCQ. This patch is intentionally source-only and
idempotent; CI calls it after fetching the pinned Mu-Silicium submodules.
"""

from pathlib import Path
import re
import sys

MARKER = b"T1101 SENSE"

def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <ScsiDisk.c>", file=sys.stderr)
        return 2

    path = Path(sys.argv[1])
    data = path.read_bytes()

    if MARKER in data:
        print(f"sense logging already present: {path}")
        return 0

    eol = b"\r\n" if b"\r\n" in data else b"\n"
    pattern = re.compile(
        rb'^([ \t]*DEBUG \(\(DEBUG_ERROR, "ScsiDiskRead10: Check Condition happened!\\n"\)\);[ \t]*\r?\n)',
        re.MULTILINE,
    )

    insertion_lines = [
        b"    {",
        b"      UINTN                 SenseIndex;",
        b"      EFI_SCSI_SENSE_DATA  *SensePtr;",
        b"",
        b'      DEBUG ((DEBUG_ERROR, "T1101 READ10 STATUS: Return=%r Host=0x%02x Target=0x%02x SenseLen=%u\\n", ReturnStatus, HostAdapterStatus, TargetStatus, (UINT32)SenseDataLength));',
        b"      for (SenseIndex = 0;",
        b"           SenseIndex < (UINTN)(SenseDataLength / sizeof (EFI_SCSI_SENSE_DATA));",
        b"           SenseIndex++) {",
        b"        SensePtr = &ScsiDiskDevice->SenseData[SenseIndex];",
        b"        DEBUG ((",
        b"          DEBUG_ERROR,",
        b'          "T1101 SENSE[%u]: key=0x%x ASC=0x%02x ASCQ=0x%02x\\n",',
        b"          (UINT32)SenseIndex,",
        b"          SensePtr->Sense_Key,",
        b"          SensePtr->Addnl_Sense_Code,",
        b"          SensePtr->Addnl_Sense_Code_Qualifier",
        b"          ));",
        b"      }",
        b"    }",
    ]
    insertion = eol.join(insertion_lines) + eol

    new_data, count = pattern.subn(lambda m: m.group(1) + insertion, data, count=1)
    if count != 1:
        print("could not find ScsiDiskRead10 Check Condition line", file=sys.stderr)
        return 1

    path.write_bytes(new_data)
    print(f"inserted SCSI sense logging into {path}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
