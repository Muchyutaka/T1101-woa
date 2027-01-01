/** @file
  MT6789 / T1101 UFS host-controller adapter for the EDK2 UFS stack.

  This driver does not implement UFS/SCSI commands. It provides:
    * the MMIO base and register accessors for UFSHCI at 0x11270000;
    * identity DMA mapping with cache maintenance;
    * low-memory DMA buffer allocation;
    * the platform hand-off flags used when LK has already initialized UFS.

  Copyright (c) 2026, T1101-WoA contributors.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Library/BaseMemoryLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/DebugLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>

#include <Protocol/DevicePath.h>
#include <Protocol/UfsHostController.h>
#include <Protocol/UfsHostControllerPlatform.h>

#define MT6789_UFS_MMIO_BASE  0x11270000ULL

//
// Standard UFSHCI registers used only for hand-off diagnostics.
//
#define UFSHCI_CAP_OFFSET      0x00
#define UFSHCI_VER_OFFSET      0x08
#define UFSHCI_IS_OFFSET       0x20
#define UFSHCI_HCS_OFFSET      0x30
#define UFSHCI_HCE_OFFSET      0x34
#define UFSHCI_HCS_DP          BIT0
#define UFSHCI_HCE_EN          BIT0

#define MT6789_UFS_DP_GUID \
  { 0x6D1F0A2E, 0x7B4C, 0x4F91, { 0x8A, 0x55, 0x2D, 0x6F, 0x71, 0x9C, 0x0B, 0x44 } }

typedef struct {
  VENDOR_DEVICE_PATH  Vendor;
  EFI_DEVICE_PATH     End;
} MT6789_UFS_DEVICE_PATH;

STATIC MT6789_UFS_DEVICE_PATH  mUfsDevicePath = {
  {
    {
      HARDWARE_DEVICE_PATH,
      HW_VENDOR_DP,
      {
        (UINT8)(sizeof (VENDOR_DEVICE_PATH)),
        (UINT8)((sizeof (VENDOR_DEVICE_PATH)) >> 8)
      }
    },
    MT6789_UFS_DP_GUID
  },
  {
    END_DEVICE_PATH_TYPE,
    END_ENTIRE_DEVICE_PATH_SUBTYPE,
    {
      (UINT8)sizeof (EFI_DEVICE_PATH),
      0
    }
  }
};

typedef struct {
  VOID                                           *HostAddress;
  UINTN                                           NumberOfBytes;
  EDKII_UFS_HOST_CONTROLLER_OPERATION             Operation;
} MT6789_UFS_DMA_MAP;

STATIC
EFI_STATUS
EFIAPI
Mt6789UfsGetMmioBar (
  IN  EDKII_UFS_HOST_CONTROLLER_PROTOCOL  *This,
  OUT UINTN                               *MmioBar
  )
{
  if (MmioBar == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *MmioBar = (UINTN)MT6789_UFS_MMIO_BASE;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
Mt6789UfsMmioReadWrite (
  IN     EDKII_UFS_HOST_CONTROLLER_PROTOCOL        *This,
  IN     EDKII_UFS_HOST_CONTROLLER_PROTOCOL_WIDTH  Width,
  IN     UINT64                                    Offset,
  IN     UINTN                                     Count,
  IN OUT VOID                                      *Buffer
  )
{
  UINTN   Index;
  UINTN   Register;
  UINTN   WidthBytes;
  UINT8   *Buffer8;
  UINT16  *Buffer16;
  UINT32  *Buffer32;
  UINT64  *Buffer64;

  if ((Buffer == NULL) || (Count == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  switch (Width) {
    case EfiUfsHcWidthUint8:
      WidthBytes = sizeof (UINT8);
      break;
    case EfiUfsHcWidthUint16:
      WidthBytes = sizeof (UINT16);
      break;
    case EfiUfsHcWidthUint32:
      WidthBytes = sizeof (UINT32);
      break;
    case EfiUfsHcWidthUint64:
      WidthBytes = sizeof (UINT64);
      break;
    default:
      return EFI_INVALID_PARAMETER;
  }

  Buffer8  = Buffer;
  Buffer16 = Buffer;
  Buffer32 = Buffer;
  Buffer64 = Buffer;

  (VOID)This;

  for (Index = 0; Index < Count; Index++) {
    Register = (UINTN)(MT6789_UFS_MMIO_BASE + Offset + (Index * WidthBytes));

    switch (Width) {
      case EfiUfsHcWidthUint8:
        Buffer8[Index] = MmioRead8 (Register);
        break;
      case EfiUfsHcWidthUint16:
        Buffer16[Index] = MmioRead16 (Register);
        break;
      case EfiUfsHcWidthUint32:
        Buffer32[Index] = MmioRead32 (Register);
        break;
      case EfiUfsHcWidthUint64:
        Buffer64[Index] = MmioRead64 (Register);
        break;
      default:
        return EFI_INVALID_PARAMETER;
    }
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
Mt6789UfsMmioWrite (
  IN     EDKII_UFS_HOST_CONTROLLER_PROTOCOL        *This,
  IN     EDKII_UFS_HOST_CONTROLLER_PROTOCOL_WIDTH  Width,
  IN     UINT64                                    Offset,
  IN     UINTN                                     Count,
  IN OUT VOID                                      *Buffer
  )
{
  UINTN   Index;
  UINTN   Register;
  UINTN   WidthBytes;
  UINT8   *Buffer8;
  UINT16  *Buffer16;
  UINT32  *Buffer32;
  UINT64  *Buffer64;

  (VOID)This;

  if ((Buffer == NULL) || (Count == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  switch (Width) {
    case EfiUfsHcWidthUint8:
      WidthBytes = sizeof (UINT8);
      break;
    case EfiUfsHcWidthUint16:
      WidthBytes = sizeof (UINT16);
      break;
    case EfiUfsHcWidthUint32:
      WidthBytes = sizeof (UINT32);
      break;
    case EfiUfsHcWidthUint64:
      WidthBytes = sizeof (UINT64);
      break;
    default:
      return EFI_INVALID_PARAMETER;
  }

  Buffer8  = Buffer;
  Buffer16 = Buffer;
  Buffer32 = Buffer;
  Buffer64 = Buffer;

  for (Index = 0; Index < Count; Index++) {
    Register = (UINTN)(MT6789_UFS_MMIO_BASE + Offset + (Index * WidthBytes));

    switch (Width) {
      case EfiUfsHcWidthUint8:
        MmioWrite8 (Register, Buffer8[Index]);
        break;
      case EfiUfsHcWidthUint16:
        MmioWrite16 (Register, Buffer16[Index]);
        break;
      case EfiUfsHcWidthUint32:
        MmioWrite32 (Register, Buffer32[Index]);
        break;
      case EfiUfsHcWidthUint64:
        MmioWrite64 (Register, Buffer64[Index]);
        break;
      default:
        return EFI_INVALID_PARAMETER;
    }
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
Mt6789UfsAllocateBuffer (
  IN     EDKII_UFS_HOST_CONTROLLER_PROTOCOL  *This,
  IN     EFI_ALLOCATE_TYPE                   Type,
  IN     EFI_MEMORY_TYPE                     MemoryType,
  IN     UINTN                               Pages,
  OUT VOID                                   **HostAddress,
  IN     UINT64                              Attributes
  )
{
  EFI_STATUS            Status;
  EFI_PHYSICAL_ADDRESS  Address;

  (VOID)This;
  (VOID)Type;
  (VOID)MemoryType;
  (VOID)Attributes;

  if (HostAddress == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  //
  // The controller may not implement 64-bit DMA addressing. Keep all
  // controller-owned buffers below 4 GiB even after RamManager adds high RAM.
  //
  Address = 0xFFFFFFFF;
  Status  = gBS->AllocatePages (
                   AllocateMaxAddress,
                   EfiBootServicesData,
                   Pages,
                   &Address
                   );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "T1101 UFS: AllocatePages(%u) failed: %r\n", Pages, Status));
    return Status;
  }

  *HostAddress = (VOID *)(UINTN)Address;

  //
  // Descriptor/common buffers are mapped once and reused while the device
  // DMAs to them. Mark them uncached to avoid stale descriptor rings.
  //
  Status = gDS->SetMemorySpaceAttributes (
                  Address,
                  EFI_PAGES_TO_SIZE (Pages),
                  EFI_MEMORY_UC
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "T1101 UFS: could not mark common buffer UC: %r\n", Status));
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
Mt6789UfsFreeBuffer (
  IN  EDKII_UFS_HOST_CONTROLLER_PROTOCOL  *This,
  IN  UINTN                               Pages,
  IN  VOID                                *HostAddress
  )
{
  (VOID)This;

  if (HostAddress == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  gBS->FreePages ((EFI_PHYSICAL_ADDRESS)(UINTN)HostAddress, Pages);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
Mt6789UfsMap (
  IN     EDKII_UFS_HOST_CONTROLLER_PROTOCOL        *This,
  IN     EDKII_UFS_HOST_CONTROLLER_OPERATION       Operation,
  IN     VOID                                      *HostAddress,
  IN OUT UINTN                                     *NumberOfBytes,
  OUT    EFI_PHYSICAL_ADDRESS                      *DeviceAddress,
  OUT    VOID                                      **Mapping
  )
{
  MT6789_UFS_DMA_MAP  *Map;

  (VOID)This;

  if ((HostAddress == NULL) || (NumberOfBytes == NULL) ||
      (DeviceAddress == NULL) || (Mapping == NULL) || (*NumberOfBytes == 0))
  {
    return EFI_INVALID_PARAMETER;
  }

  Map = AllocateZeroPool (sizeof (*Map));
  if (Map == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Map->HostAddress   = HostAddress;
  Map->NumberOfBytes = *NumberOfBytes;
  Map->Operation     = Operation;

  //
  // This platform uses identity physical/virtual addressing in UEFI.
  //
  *DeviceAddress = (EFI_PHYSICAL_ADDRESS)(UINTN)HostAddress;
  *Mapping       = Map;

  if (Operation == EdkiiUfsHcOperationBusMasterRead) {
    //
    // Device reads system memory (e.g. a SCSI WRITE data buffer).
    //
    WriteBackDataCacheRange (HostAddress, *NumberOfBytes);
  } else if (Operation == EdkiiUfsHcOperationBusMasterWrite) {
    //
    // Device writes system memory (e.g. a SCSI READ data buffer).
    //
    InvalidateDataCacheRange (HostAddress, *NumberOfBytes);
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
Mt6789UfsUnmap (
  IN  EDKII_UFS_HOST_CONTROLLER_PROTOCOL  *This,
  IN  VOID                                *Mapping
  )
{
  MT6789_UFS_DMA_MAP  *Map;

  (VOID)This;

  if (Mapping == NULL) {
    return EFI_SUCCESS;
  }

  Map = Mapping;

  if (Map->Operation == EdkiiUfsHcOperationBusMasterWrite) {
    //
    // The device has completed a write to memory; discard stale CPU cache.
    //
    InvalidateDataCacheRange (Map->HostAddress, Map->NumberOfBytes);
  }

  FreePool (Map);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
Mt6789UfsFlush (
  IN  EDKII_UFS_HOST_CONTROLLER_PROTOCOL  *This
  )
{
  (VOID)This;
  return EFI_SUCCESS;
}

STATIC EDKII_UFS_HOST_CONTROLLER_PROTOCOL  mUfsHostController = {
  Mt6789UfsGetMmioBar,
  Mt6789UfsAllocateBuffer,
  Mt6789UfsFreeBuffer,
  Mt6789UfsMap,
  Mt6789UfsUnmap,
  Mt6789UfsFlush,
  Mt6789UfsMmioReadWrite,
  Mt6789UfsMmioWrite
};

STATIC EDKII_UFS_HC_PLATFORM_PROTOCOL  mUfsPlatform = {
  EDKII_UFS_HC_PLATFORM_PROTOCOL_VERSION,
  NULL,
  NULL,
  EdkiiUfsCardRefClkFreqObsolete,
  FALSE,
  FALSE
};

EFI_STATUS
EFIAPI
Mt6789UfsHcEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  EFI_HANDLE  ControllerHandle;
  UINT32      Capabilities;
  UINT32      Version;
  UINT32      InterruptStatus;
  UINT32      HostStatus;
  UINT32      HostEnable;

  Capabilities    = MmioRead32 (MT6789_UFS_MMIO_BASE + UFSHCI_CAP_OFFSET);
  Version         = MmioRead32 (MT6789_UFS_MMIO_BASE + UFSHCI_VER_OFFSET);
  InterruptStatus = MmioRead32 (MT6789_UFS_MMIO_BASE + UFSHCI_IS_OFFSET);
  HostStatus      = MmioRead32 (MT6789_UFS_MMIO_BASE + UFSHCI_HCS_OFFSET);
  HostEnable      = MmioRead32 (MT6789_UFS_MMIO_BASE + UFSHCI_HCE_OFFSET);

  DEBUG ((
    DEBUG_WARN,
    "T1101 UFS HC: CAP=0x%08x VER=0x%08x IS=0x%08x HCS=0x%08x HCE=0x%08x\n",
    Capabilities,
    Version,
    InterruptStatus,
    HostStatus,
    HostEnable
    ));

  //
  // If LK left the controller and link running, tell the EDK2 UFS stack not
  // to reset/start them. Otherwise let the standard stack perform init.
  //
  mUfsPlatform.SkipHceReenable = ((HostEnable & UFSHCI_HCE_EN) != 0);
  mUfsPlatform.SkipLinkStartup = ((HostStatus & UFSHCI_HCS_DP) != 0);

  ControllerHandle = NULL;
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &ControllerHandle,
                  &gEfiDevicePathProtocolGuid,
                  &mUfsDevicePath,
                  &gEdkiiUfsHostControllerProtocolGuid,
                  &mUfsHostController,
                  &gEdkiiUfsHcPlatformProtocolGuid,
                  &mUfsPlatform,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "T1101 UFS HC: install protocols failed: %r\n", Status));
    return Status;
  }

  DEBUG ((
    DEBUG_WARN,
    "T1101 UFS HC: adapter installed; skip HCE=%d skip link=%d\n",
    mUfsPlatform.SkipHceReenable,
    mUfsPlatform.SkipLinkStartup
    ));

  return EFI_SUCCESS;
}
