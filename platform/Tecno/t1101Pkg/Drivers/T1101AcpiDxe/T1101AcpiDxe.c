/** @file
  Install the minimal MT6789/T1101 ACPI core tables and the UFSHCI SSDT.

  The tables are copied from the verified MT6789 reference baseline.  The
  MADT GICC entries get the T1101 GIC redistributor bases (GICD 0xC000000,
  GICR 0xC040000 + 0x20000 * CPU).  The UFS SSDT describes the MT6789 UFS
  controller at 0x11270000, GSI 169, with the CC_010901 compatible ID that
  binds Windows inbox storufs.sys.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <PiDxe.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/AcpiTable.h>

#include "CoreTables.h"
#include "CpuTopologyTables.h"
#include "T1101UfsAml.h"

#define T1101_GICD_BASE       0x0C000000ULL
#define T1101_GICR_BASE       0x0C040000ULL
#define T1101_GICR_STRIDE     0x00020000ULL
#define T1101_MADT_GICC_OFF   0x002C
#define T1101_MADT_GICC_LEN   0x0050
#define T1101_GICC_GICR_OFF   0x003C

STATIC
UINT8
AcpiChecksum (
  IN CONST UINT8  *Table,
  IN UINTN         Length,
  IN UINTN         ChecksumOffset
  )
{
  UINT8  Sum;
  UINTN  Index;

  Sum = 0;
  for (Index = 0; Index < Length; Index++) {
    if (Index != ChecksumOffset) {
      Sum = (UINT8)(Sum + Table[Index]);
    }
  }

  return (UINT8)(0U - Sum);
}

STATIC
EFI_STATUS
InstallTable (
  IN EFI_ACPI_TABLE_PROTOCOL  *Acpi,
  IN VOID                     *Table,
  IN UINTN                     Size,
  OUT UINTN                   *Key
  )
{
  return Acpi->InstallAcpiTable (Acpi, Table, Size, Key);
}

EFI_STATUS
EFIAPI
T1101AcpiDxeEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                 Status;
  EFI_ACPI_TABLE_PROTOCOL   *Acpi;
  UINT8                     *Madt;
  UINTN                      Index;
  UINTN                      Key;
  UINT64                     Gicr;

  (VOID)ImageHandle;
  (VOID)SystemTable;
  (VOID)mBaselineMadt;
  (VOID)mEfficiencyMadt;

  Status = gBS->LocateProtocol (&gEfiAcpiTableProtocolGuid, NULL, (VOID **)&Acpi);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "T1101Acpi: no ACPI table protocol: %r\n", Status));
    return Status;
  }

  Madt = AllocateCopyPool (sizeof (mMadt), mMadt);
  if (Madt == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  for (Index = 0; Index < 8; Index++) {
    Gicr = T1101_GICR_BASE + (Index * T1101_GICR_STRIDE);
    CopyMem (
      Madt + T1101_MADT_GICC_OFF + (Index * T1101_MADT_GICC_LEN) + T1101_GICC_GICR_OFF,
      &Gicr,
      sizeof (Gicr)
      );
  }

  Madt[9] = 0;
  Madt[9] = AcpiChecksum (Madt, sizeof (mMadt), 9);

  Status = InstallTable (Acpi, (VOID *)mDsdt, sizeof (mDsdt), &Key);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "T1101Acpi: DSDT install failed: %r\n", Status));
    goto Done;
  }

  Status = InstallTable (Acpi, (VOID *)mFadt, sizeof (mFadt), &Key);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "T1101Acpi: FADT install failed: %r\n", Status));
    goto Done;
  }

  Status = InstallTable (Acpi, Madt, sizeof (mMadt), &Key);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "T1101Acpi: MADT install failed: %r\n", Status));
    goto Done;
  }

  Status = InstallTable (Acpi, (VOID *)mGtdt, sizeof (mGtdt), &Key);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "T1101Acpi: GTDT install failed: %r\n", Status));
    goto Done;
  }

  Status = InstallTable (Acpi, (VOID *)mProcessorTopology, sizeof (mProcessorTopology), &Key);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "T1101Acpi: PPTT install failed: %r\n", Status));
  }

  Status = InstallTable (Acpi, (VOID *)mT1101UfsAml, sizeof (mT1101UfsAml), &Key);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "T1101Acpi: UFS SSDT install failed: %r\n", Status));
  } else {
    DEBUG ((DEBUG_INFO, "T1101Acpi: DSDT/FADT/MADT/GTDT/PPTT/UFS SSDT installed\n"));
  }

Done:
  FreePool (Madt);
  return Status;
}
