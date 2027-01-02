#!/usr/bin/env python3
"""Disable SAN's busy-wait UART serial backend for T1101 bring-up.

The RELEASE SAN build maps SerialPortLib to MediaTek's UartSerialPortLib.
Its initialization is empty, but SerialPortWrite() busy-waits forever on
UART LSR bit 5 with no timeout.  An early ASSERT/error path can therefore
stall before the framebuffer diagnostic appears on units without the UART
adapter/clock configuration.  T1101 bring-up uses the screen, so route all
such calls to the null serial library until a validated UART setup exists.
"""
from pathlib import Path
import sys

OLD = b"SerialPortLib|MediaTekPkg/Library/UartSerialPortLib/UartSerialPortLib.inf"
NEW = (
    b"SerialPortLib|Common/edk2/MdePkg/Library/BaseSerialPortLibNull/"
    b"BaseSerialPortLibNull.inf # T1101_NO_UART_POLL"
)
MARKER = b"T1101_NO_UART_POLL"


def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <MediaTekCommonDsc.inc>", file=sys.stderr)
        return 2

    path = Path(sys.argv[1])
    data = path.read_bytes()
    if MARKER in data:
        print(f"UART poll patch already present: {path}")
        return 0

    count = data.count(OLD)
    if count == 0:
        print("could not find SAN UartSerialPortLib mapping", file=sys.stderr)
        return 1

    path.write_bytes(data.replace(OLD, NEW))
    print(f"routed {count} SAN SerialPortLib mapping(s) to Null for T1101")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
