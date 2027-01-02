#!/usr/bin/env python3
"""Add MT6789 NOP-IN timeout state logging to Mu_Basecore UFS driver."""
from pathlib import Path
import sys

MARKER = b"T1101_NOP_DEBUG"

def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <UfsPassThruHci.c>", file=sys.stderr)
        return 2
    path = Path(sys.argv[1])
    data = path.read_bytes()
    if MARKER in data:
        print(f"NOP debug already present: {path}")
        return 0

    old = (
        b"  Status = UfsWaitMemSet (Private, UFS_HC_UTRLDBR_OFFSET, BIT0 << Slot, 0, UFS_TIMEOUT);\r\n"
        b"  if (EFI_ERROR (Status)) {\r\n"
        b"    goto Exit;\r\n"
        b"  }"
    )
    new = (
        b"  Status = UfsWaitMemSet (Private, UFS_HC_UTRLDBR_OFFSET, BIT0 << Slot, 0, UFS_TIMEOUT);\r\n"
        b"  if (EFI_ERROR (Status)) {\r\n"
        b"    UINT32 Dbr, Rsr, Tmrl, Hce, Hcs, Is;\r\n"
        b"    UfsMmioRead32 (Private, UFS_HC_UTRLDBR_OFFSET, &Dbr);\r\n"
        b"    UfsMmioRead32 (Private, UFS_HC_UTRLRSR_OFFSET, &Rsr);\r\n"
        b"    UfsMmioRead32 (Private, UFS_HC_UTMRLRSR_OFFSET, &Tmrl);\r\n"
        b"    UfsMmioRead32 (Private, UFS_HC_ENABLE_OFFSET, &Hce);\r\n"
        b"    UfsMmioRead32 (Private, UFS_HC_STATUS_OFFSET, &Hcs);\r\n"
        b"    UfsMmioRead32 (Private, UFS_HC_IS_OFFSET, &Is);\r\n"
        b"    DEBUG ((DEBUG_ERROR, \"T1101_NOP_DEBUG slot=%u DBR=0x%08x RSR=0x%08x TMRL=0x%08x HCE=0x%08x HCS=0x%08x IS=0x%08x OCS=0x%02x Resp=0x%02x\\n\",\r\n"
        b"      (UINT32)Slot, Dbr, Rsr, Tmrl, Hce, Hcs, Is, Trd->Ocs, NopInUpiu->Resp));\r\n"
        b"    goto Exit;\r\n"
        b"  }"
    )
    if old not in data:
        print("could not find NOP IN wait block", file=sys.stderr)
        return 1
    path.write_bytes(data.replace(old, new, 1))
    print(f"added NOP IN timeout diagnostics to {path}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
