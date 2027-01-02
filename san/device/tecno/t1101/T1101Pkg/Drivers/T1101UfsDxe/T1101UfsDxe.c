/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * T1101 (TECNO MegaPad 11 / MT6789) read-only UFSHCI 2.0 Block I/O driver.
 *
 * Adapted from the public SAN_Device_Itel_P13001L UfsRead/ReadWire.c and
 * UfsBlock.c (BSD-2-Clause-Patent). Differences from that board package:
 *   - no BootInfo HOB, FDT, BootloaderConfig or RecoveryGuard dependency;
 *   - no Itel LUN2 / 62507007 LBA / 4096-byte geometry assumptions;
 *   - probes LUN 0..7 with TUR/INQUIRY/READ CAPACITY10 and takes the actual
 *     block size and last LBA from each device;
 *   - installs one READ-ONLY BlockIo handle per responding LUN, so the stock
 *     DiskIo/PartitionDxe/Fat stack can enumerate it without any writes;
 *   - reuses LK's already-active UFS link (no PHY reset, UIC or query opcodes).
 *
 * Warning: this image is tested with RAM-only fastboot boot only.
 */
#include <PiDxe.h>
#include <Guid/EventGroup.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DmaLib.h>
#include <Library/IoLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Library/UefiLib.h>
#include <Protocol/BlockIo.h>
#include <Protocol/DevicePath.h>

/* Stock DTB: /soc/ufshci@11270000 reg = 0x11270000 + 0x2300. */
#define UFS_HC_BASE     0x11270000U
#define UFS_DMA_PAGES   18U
#define UFS_DATA_BYTES  65536U
#define UFS_CMD_OFFSET  4096U
#define UFS_DATA_OFFSET 8192U
#define UFS_RESP_OFFSET 128U
#define UFS_PRDT_OFFSET 256U
#define UFS_CMD_BYTES   272U
#define UFS_MAX_LUN     8U

STATIC UINT8                 *mDma;
STATIC UINT8                 *mTrd;
STATIC UINT8                 *mCmd;
STATIC UINT8                 *mResp;
STATIC UINT8                 *mData;
STATIC EFI_PHYSICAL_ADDRESS   mBus;
STATIC VOID                  *mMapping;
STATIC UINT32                 mOldBa;
STATIC UINT32                 mOldBau;
STATIC UINT32                 mOldRun;
STATIC UINT32                 mOldIe;
STATIC BOOLEAN                mListSwapped;
STATIC BOOLEAN                mBusy;
STATIC UINT8                  mTag;
STATIC UINT8                  mSenseKey;
STATIC UINT32                 mInitialHcs;
STATIC UINT32                 mInitialHce;
STATIC EFI_STATUS             mInitStatus = EFI_NOT_STARTED;

#pragma pack(1)
typedef struct {
  VENDOR_DEVICE_PATH          Controller;
  UINT64                      Base;
  UFS_DEVICE_PATH             Ufs;
  EFI_DEVICE_PATH_PROTOCOL    End;
} T1101_UFS_DEVICE_PATH;
#pragma pack()

typedef struct {
  UINT8                       Lun;
  UINT32                      BlockSize;
  UINT32                      LastLba;
  BOOLEAN                     Valid;
  BOOLEAN                     Publish;
  EFI_BLOCK_IO_MEDIA          Media;
  EFI_BLOCK_IO_PROTOCOL       BlockIo;
  T1101_UFS_DEVICE_PATH       Path;
  EFI_HANDLE                  Handle;
} T1101_UFS_LUN;

STATIC T1101_UFS_LUN          mLuns[UFS_MAX_LUN];

STATIC EFI_GUID mT1101UfsControllerGuid = {
  0xc7be81cb, 0xcc67, 0x4e0f, {0xab, 0x8a, 0x2f, 0x62, 0x1f, 0x6b, 0xfa, 0x16}
};

STATIC UINT32 HcRead(UINT32 Offset)
{
  return MmioRead32 (UFS_HC_BASE + Offset);
}

STATIC VOID HcWrite(UINT32 Offset, UINT32 Value)
{
  MmioWrite32 (UFS_HC_BASE + Offset, Value);
  MemoryFence ();
}

STATIC BOOLEAN HcWait(UINT32 Offset, UINT32 Mask, UINT32 Value, UINTN Polls)
{
  while (Polls--) {
    if ((HcRead (Offset) & Mask) == Value) {
      return TRUE;
    }
    MicroSecondDelay (100);
  }
  return FALSE;
}

STATIC VOID PutLe32(UINT8 *P, UINT32 V)
{
  UINT32 I;
  for (I = 0; I < 4; ++I) {
    P[I] = (UINT8)(V >> (I * 8));
  }
}

STATIC VOID PutBe32(UINT8 *P, UINT32 V)
{
  UINT32 I;
  for (I = 0; I < 4; ++I) {
    P[I] = (UINT8)(V >> ((3 - I) * 8));
  }
}

STATIC UINT32 GetBe32(CONST UINT8 *P)
{
  return ((UINT32)P[0] << 24) | ((UINT32)P[1] << 16) | ((UINT32)P[2] << 8) | P[3];
}

/* UFSHCI 2.0 UTRD + Command UPIU + PRDT; only non-writing SCSI read opcodes. */
STATIC BOOLEAN BuildUpiu(UINT8 Lun, CONST UINT8 Cdb[16], UINT32 Bytes)
{
  UINTN I;

  if (!mTrd || !mCmd || Bytes > UFS_DATA_BYTES) {
    return FALSE;
  }
  switch (Cdb[0]) {
    case 0x00:  /* TEST UNIT READY */
      if (Bytes) return FALSE;
      break;
    case 0x12:  /* INQUIRY */
      if (Bytes < 36 || Bytes != Cdb[4]) return FALSE;
      break;
    case 0x25:  /* READ CAPACITY10 */
      if (Bytes != 8) return FALSE;
      break;
    case 0x28:  /* READ10 */
      if (!Bytes || (Bytes % 512) != 0) return FALSE;
      break;
    default:
      return FALSE;
  }

  ZeroMem (mTrd, 32);
  ZeroMem (mCmd, UFS_CMD_BYTES);
  ZeroMem (mResp, 64);
  if (Bytes) {
    ZeroMem (mData, UFS_DATA_BYTES);
  }

  PutLe32 (mTrd + 0,  0x11000000U | (Bytes ? 0x04000000U : 0));
  PutLe32 (mTrd + 8,  15);
  PutLe32 (mTrd + 16, (UINT32)(mBus + UFS_CMD_OFFSET));
  PutLe32 (mTrd + 20, (UINT32)((mBus + UFS_CMD_OFFSET) >> 32));
  PutLe32 (mTrd + 24, ((UFS_RESP_OFFSET / 4U) << 16) | 16U);
  PutLe32 (mTrd + 28, (64U << 16) | (Bytes ? 1U : 0U));

  mCmd[0] = 1;
  mCmd[1] = Bytes ? 0x41 : 1;
  mCmd[2] = Lun;
  mCmd[3] = mTag++;
  PutBe32 (mCmd + 12, Bytes);
  CopyMem (mCmd + 16, Cdb, 16);
  if (Bytes) {
    PutLe32 (mCmd + UFS_PRDT_OFFSET,      (UINT32)(mBus + UFS_DATA_OFFSET));
    PutLe32 (mCmd + UFS_PRDT_OFFSET + 4,  (UINT32)((mBus + UFS_DATA_OFFSET) >> 32));
    PutLe32 (mCmd + UFS_PRDT_OFFSET + 12, Bytes - 1);
  }
  MemoryFence ();
  return TRUE;
}

/* 1 = GOOD, -1 = UNIT ATTENTION (sense key 6), 0 = error/malformed. */
STATIC INTN DecodeResponse(VOID)
{
  UINT16 Segment;
  UINT16 Sense;
  UINT8  Desc;
  UINT8  Key;

  if ((mTrd[8] & 15) != 0 || mResp[0] != 0x21 || mResp[2] != 2 ||
      (mResp[4] & 15) || mResp[6] > 1 || mResp[8] ||
      (mResp[1] & 0x60) || mResp[12] || mResp[13] || mResp[14] || mResp[15]) {
    return 0;
  }
  Segment = (UINT16)((mResp[10] << 8) | mResp[11]);
  Sense   = (UINT16)((mResp[32] << 8) | mResp[33]);
  if (Segment > 32 || (Segment && Segment < 2) || Sense > 30 ||
      (Sense && (Segment < 2 || Sense > Segment - 2))) {
    return 0;
  }
  if (mResp[7] == 0) {
    return (mResp[6] == 0 && Sense == 0) ? 1 : 0;
  }
  if (mResp[7] != 2 || Sense < 8) {
    return 0;
  }
  if (mResp[41] > Sense - 8) {
    return 0;
  }
  Desc = mResp[34] & 0x7f;
  if (Desc == 0x70 || Desc == 0x71) {
    Key = mResp[36] & 0x0f;
  } else if (Desc == 0x72 || Desc == 0x73) {
    Key = mResp[35] & 0x0f;
  } else {
    return 0;
  }
  mSenseKey = Key;
  return (Key == 6) ? -1 : 0;
}

STATIC EFI_STATUS SendCommand(UINT8 Lun, CONST UINT8 Cdb[16], UINT32 Bytes)
{
  INTN Decoded;

  mSenseKey = 0xff;
  if (HcRead (0x58) != 0 || !BuildUpiu (Lun, Cdb, Bytes)) {
    return EFI_INVALID_PARAMETER;
  }
  HcWrite (0x58, 1);
  if (!HcWait (0x58, 1, 0, 20000)) {
    return EFI_TIMEOUT;
  }
  HcWrite (0x20, 1);
  Decoded = DecodeResponse ();
  if (Decoded == 1) {
    return EFI_SUCCESS;
  }
  if (Decoded == -1) {
    return EFI_NOT_READY;
  }
  return EFI_DEVICE_ERROR;
}

STATIC EFI_STATUS OpenTransport(VOID)
{
  EFI_STATUS           Status;
  UINTN                Bytes = UFS_DMA_PAGES * EFI_PAGE_SIZE;
  EFI_PHYSICAL_ADDRESS Base;

  mInitialHcs = HcRead (0x30);
  mInitialHce = HcRead (0x34);
  if (HcRead (8) != 0x200 || !(mInitialHce & 1) || (mInitialHcs & 15) != 15 ||
      HcRead (0x58) || HcRead (0x78)) {
    return EFI_NOT_READY;
  }
  Status = DmaAllocateBuffer (EfiBootServicesData, UFS_DMA_PAGES, (VOID **)&mDma);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = DmaMap (MapOperationBusMasterCommonBuffer, mDma, &Bytes, &mBus, &mMapping);
  if (EFI_ERROR (Status)) {
    DmaFreeBuffer (UFS_DMA_PAGES, mDma);
    mDma = NULL;
    return Status;
  }
  if (Bytes != UFS_DMA_PAGES * EFI_PAGE_SIZE || (mBus & 4095) ||
      mBus > 0xffffffffULL - Bytes) {
    DmaUnmap (mMapping);
    mMapping = NULL;
    DmaFreeBuffer (UFS_DMA_PAGES, mDma);
    mDma = NULL;
    return EFI_UNSUPPORTED;
  }
  mTrd  = mDma;
  mCmd  = mDma + UFS_CMD_OFFSET;
  mResp = mCmd + UFS_RESP_OFFSET;
  mData = mDma + UFS_DATA_OFFSET;
  ZeroMem (mDma, Bytes);

  mOldBa   = HcRead (0x50);
  mOldBau  = HcRead (0x54);
  mOldRun  = HcRead (0x60);
  mOldIe   = HcRead (0x24);
  HcWrite (0x24, 0);
  HcWrite (0x60, 0);
  if (!HcWait (0x60, 1, 0, 1000)) {
    HcWrite (0x24, mOldIe);
    HcWrite (0x60, mOldRun);
    DmaUnmap (mMapping);
    mMapping = NULL;
    DmaFreeBuffer (UFS_DMA_PAGES, mDma);
    mDma = NULL;
    return EFI_TIMEOUT;
  }
  HcWrite (0x50, (UINT32)mBus);
  HcWrite (0x54, (UINT32)(mBus >> 32));
  mListSwapped = TRUE;
  HcWrite (0x60, 1);
  return EFI_SUCCESS;
}

STATIC BOOLEAN CloseTransport(VOID)
{
  if (mListSwapped) {
    if (!HcWait (0x58, MAX_UINT32, 0, 20000)) {
      return FALSE;
    }
    HcWrite (0x60, 0);
    if (!HcWait (0x60, 1, 0, 1000)) {
      return FALSE;
    }
    HcWrite (0x50, mOldBa);
    HcWrite (0x54, mOldBau);
    HcWrite (0x60, mOldRun);
    HcWrite (0x24, mOldIe);
    mListSwapped = FALSE;
  }
  if (mMapping) {
    DmaUnmap (mMapping);
    mMapping = NULL;
  }
  if (mDma) {
    DmaFreeBuffer (UFS_DMA_PAGES, mDma);
    mDma = NULL;
  }
  return TRUE;
}

STATIC T1101_UFS_LUN *FindContext(EFI_BLOCK_IO_PROTOCOL *This)
{
  UINTN Index;
  for (Index = 0; Index < UFS_MAX_LUN; ++Index) {
    if (mLuns[Index].Valid && &mLuns[Index].BlockIo == This) {
      return &mLuns[Index];
    }
  }
  return NULL;
}

STATIC EFI_STATUS EFIAPI BlockReset(EFI_BLOCK_IO_PROTOCOL *This, BOOLEAN ExtendedMedia)
{
  T1101_UFS_LUN *Ctx = FindContext (This);
  UINT8          Cdb[16] = {0};
  EFI_STATUS     Status;
  UINT8          Retry;

  (VOID)ExtendedMedia;
  if (!Ctx || mBusy) {
    return EFI_INVALID_PARAMETER;
  }
  mBusy = TRUE;
  for (Retry = 0; Retry < 3; ++Retry) {
    Status = SendCommand (Ctx->Lun, Cdb, 0);
    if (!EFI_ERROR (Status) || mSenseKey != 6) {
      break;
    }
  }
  mBusy = FALSE;
  return Status;
}

STATIC EFI_STATUS ReadRange(T1101_UFS_LUN *Ctx, UINT32 Lba, UINT32 Blocks, VOID *Buffer)
{
  UINT8      Cdb[16] = {0};
  EFI_STATUS Status;
  UINT32     Bytes = Blocks * Ctx->BlockSize;

  Cdb[0] = 0x28;
  PutBe32 (Cdb + 2, Lba);
  Cdb[7] = (UINT8)(Blocks >> 8);
  Cdb[8] = (UINT8)Blocks;
  Status = SendCommand (Ctx->Lun, Cdb, Bytes);
  if (!EFI_ERROR (Status)) {
    CopyMem (Buffer, mData, Bytes);
  }
  return Status;
}

STATIC EFI_STATUS EFIAPI BlockRead(
  EFI_BLOCK_IO_PROTOCOL *This,
  UINT32                 MediaId,
  EFI_LBA                Lba,
  UINTN                  BufferSize,
  VOID                  *Buffer
  )
{
  T1101_UFS_LUN *Ctx = FindContext (This);
  UINT8         *Out = Buffer;
  UINTN          Count;
  UINTN          Part;
  UINT32         MaxBlocks;
  EFI_STATUS     Status = EFI_SUCCESS;

  if (!Ctx) {
    return EFI_INVALID_PARAMETER;
  }
  if (MediaId != Ctx->Media.MediaId) {
    return EFI_MEDIA_CHANGED;
  }
  if (!Ctx->Media.MediaPresent || BufferSize == 0 || !Buffer) {
    return EFI_NO_MEDIA;
  }
  if ((BufferSize % Ctx->BlockSize) != 0) {
    return EFI_BAD_BUFFER_SIZE;
  }
  Count = BufferSize / Ctx->BlockSize;
  if (Lba > Ctx->LastLba || Count - 1 > (UINTN)(Ctx->LastLba - Lba)) {
    return EFI_INVALID_PARAMETER;
  }
  if (mBusy) {
    return EFI_NOT_READY;
  }
  mBusy     = TRUE;
  MaxBlocks = UFS_DATA_BYTES / Ctx->BlockSize;
  while (Count) {
    Part   = MIN (Count, MaxBlocks);
    Status = ReadRange (Ctx, (UINT32)Lba, (UINT32)Part, Out);
    if (EFI_ERROR (Status)) {
      break;
    }
    Out   += Part * Ctx->BlockSize;
    Lba   += Part;
    Count -= Part;
  }
  mBusy = FALSE;
  return Status;
}

STATIC EFI_STATUS EFIAPI BlockWrite(
  EFI_BLOCK_IO_PROTOCOL *This,
  UINT32                 MediaId,
  EFI_LBA                Lba,
  UINTN                  BufferSize,
  VOID                  *Buffer
  )
{
  (VOID)This; (VOID)MediaId; (VOID)Lba; (VOID)BufferSize; (VOID)Buffer;
  return EFI_WRITE_PROTECTED;
}

STATIC EFI_STATUS EFIAPI BlockFlush(EFI_BLOCK_IO_PROTOCOL *This)
{
  return FindContext (This) ? EFI_SUCCESS : EFI_INVALID_PARAMETER;
}

STATIC EFI_STATUS ProbeLuns(VOID)
{
  UINT8      Lun;
  UINT8      Cdb[16];
  UINT8      Retry;
  UINT32     BlockSize;
  UINT32     LastLba;
  EFI_STATUS Status;

  ZeroMem (mLuns, sizeof (mLuns));
  for (Lun = 0; Lun < UFS_MAX_LUN; ++Lun) {
    ZeroMem (Cdb, sizeof (Cdb));
    for (Retry = 0; Retry < 3; ++Retry) {
      Status = SendCommand (Lun, Cdb, 0);
      if (!EFI_ERROR (Status) || mSenseKey != 6) {
        break;
      }
    }
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_INFO, "T1101 UFS LUN%u TUR: %r (sense %02x)\n", Lun, Status, mSenseKey));
      continue;
    }

    ZeroMem (Cdb, sizeof (Cdb));
    Cdb[0] = 0x12;
    Cdb[4] = 36;
    Status = SendCommand (Lun, Cdb, 36);
    DEBUG ((DEBUG_INFO, "T1101 UFS LUN%u INQUIRY: %r\n", Lun, Status));

    ZeroMem (Cdb, sizeof (Cdb));
    Cdb[0] = 0x25;
    Status = SendCommand (Lun, Cdb, 8);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_INFO, "T1101 UFS LUN%u READ CAPACITY10: %r\n", Lun, Status));
      continue;
    }
    LastLba   = GetBe32 (mData);
    BlockSize = GetBe32 (mData + 4);
    if (LastLba == 0xffffffffU || BlockSize < 512 || BlockSize > 65536 ||
        (BlockSize & (BlockSize - 1)) != 0) {
      DEBUG ((DEBUG_WARN, "T1101 UFS LUN%u bad geometry block=%u last=%u\n", Lun, BlockSize, LastLba));
      continue;
    }
    mLuns[Lun].Lun       = Lun;
    mLuns[Lun].BlockSize = BlockSize;
    mLuns[Lun].LastLba   = LastLba;
    mLuns[Lun].Valid     = TRUE;
    DEBUG ((DEBUG_INFO, "T1101 UFS LUN%u: block=%u last_lba=%u (%llu MiB)\n",
      Lun, BlockSize, LastLba,
      DivU64x32 ((UINT64)(LastLba + 1) * BlockSize, 1048576)));

    ZeroMem (&mLuns[Lun].Media, sizeof (mLuns[Lun].Media));
    mLuns[Lun].Media.MediaId                      = 1;
    mLuns[Lun].Media.MediaPresent                 = TRUE;
    mLuns[Lun].Media.ReadOnly                     = TRUE;
    mLuns[Lun].Media.BlockSize                    = BlockSize;
    mLuns[Lun].Media.LastBlock                    = LastLba;
    mLuns[Lun].Media.IoAlign                      = 1;
    mLuns[Lun].Media.LogicalBlocksPerPhysicalBlock = 1;
    mLuns[Lun].Media.OptimalTransferLengthGranularity = 16;

    mLuns[Lun].BlockIo.Revision     = EFI_BLOCK_IO_PROTOCOL_REVISION3;
    mLuns[Lun].BlockIo.Media        = &mLuns[Lun].Media;
    mLuns[Lun].BlockIo.Reset        = BlockReset;
    mLuns[Lun].BlockIo.ReadBlocks   = BlockRead;
    mLuns[Lun].BlockIo.WriteBlocks  = BlockWrite;
    mLuns[Lun].BlockIo.FlushBlocks  = BlockFlush;
  }
  return EFI_SUCCESS;
}

/* Live T1101 sysfs (2027-01-02) maps the three UFS logical units as:
 *   SCSI LUN 0 -> sda  4 MiB UFS boot LU
 *   SCSI LUN 1 -> sdb  4 MiB UFS boot LU
 *   SCSI LUN 2 -> sdc  ~238 GiB data LU with the outer GPT and 78 partitions.
 * Expose only the large data LU as BlockIo so PartitionDxe never scans the
 * protected boot LUs. Prefer LUN 2 explicitly; otherwise take the largest
 * ready LUN above 1 GiB. All LUNs are still probed and logged read-only.
 */
STATIC VOID SelectDataLun(VOID)
{
  UINTN  Index;
  UINTN  Best = UFS_MAX_LUN;
  UINT64 BestBytes = 0;

  if (2 < UFS_MAX_LUN && mLuns[2].Valid &&
      (UINT64)(mLuns[2].LastLba + 1) * mLuns[2].BlockSize >= SIZE_1GB) {
    mLuns[2].Publish = TRUE;
    return;
  }
  for (Index = 0; Index < UFS_MAX_LUN; ++Index) {
    UINT64 Bytes;
    if (!mLuns[Index].Valid) {
      continue;
    }
    Bytes = (UINT64)(mLuns[Index].LastLba + 1) * mLuns[Index].BlockSize;
    if (Bytes >= SIZE_1GB && Bytes > BestBytes) {
      BestBytes = Bytes;
      Best = Index;
    }
  }
  if (Best < UFS_MAX_LUN) {
    mLuns[Best].Publish = TRUE;
  }
}

STATIC EFI_STATUS InstallLuns(VOID)
{
  UINTN      Index;
  EFI_STATUS Status;
  EFI_HANDLE Handle;

  for (Index = 0; Index < UFS_MAX_LUN; ++Index) {
    if (!mLuns[Index].Valid || !mLuns[Index].Publish) {
      continue;
    }
    ZeroMem (&mLuns[Index].Path, sizeof (mLuns[Index].Path));
    mLuns[Index].Path.Controller.Header.Type = HARDWARE_DEVICE_PATH;
    mLuns[Index].Path.Controller.Header.SubType = HW_VENDOR_DP;
    mLuns[Index].Path.Controller.Header.Length[0] =
      (UINT8)(sizeof (mLuns[Index].Path.Controller) + sizeof (mLuns[Index].Path.Base));
    CopyMem (&mLuns[Index].Path.Controller.Guid, &mT1101UfsControllerGuid,
      sizeof (mT1101UfsControllerGuid));
    mLuns[Index].Path.Base = UFS_HC_BASE;
    mLuns[Index].Path.Ufs.Header.Type = MESSAGING_DEVICE_PATH;
    mLuns[Index].Path.Ufs.Header.SubType = MSG_UFS_DP;
    mLuns[Index].Path.Ufs.Header.Length[0] = (UINT8)sizeof (mLuns[Index].Path.Ufs);
    mLuns[Index].Path.Ufs.Pun = 0;
    mLuns[Index].Path.Ufs.Lun = mLuns[Index].Lun;
    mLuns[Index].Path.End.Type = END_DEVICE_PATH_TYPE;
    mLuns[Index].Path.End.SubType = END_ENTIRE_DEVICE_PATH_SUBTYPE;
    mLuns[Index].Path.End.Length[0] = (UINT8)sizeof (mLuns[Index].Path.End);

    Handle = NULL;
    Status = gBS->InstallMultipleProtocolInterfaces (
                    &Handle,
                    &gEfiDevicePathProtocolGuid, &mLuns[Index].Path,
                    &gEfiBlockIoProtocolGuid,    &mLuns[Index].BlockIo,
                    NULL
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "T1101 UFS LUN%u install: %r\n", mLuns[Index].Lun, Status));
      continue;
    }
    mLuns[Index].Handle = Handle;
    gBS->ConnectController (Handle, NULL, NULL, TRUE);
  }
  return EFI_SUCCESS;
}

STATIC VOID EFIAPI ReportOnReadyToBoot(EFI_EVENT Event, VOID *Context)
{
  UINTN Index;

  (VOID)Event;
  (VOID)Context;

  Print (L"T1101 UFS: HCS=%08x HCE=%x status=%r\r\n", mInitialHcs, mInitialHce, mInitStatus);
  for (Index = 0; Index < UFS_MAX_LUN; ++Index) {
    if (mLuns[Index].Valid) {
      Print (L"T1101 UFS LUN%u %s block=%u last_lba=%u (%llu MiB)\r\n",
        mLuns[Index].Lun,
        mLuns[Index].Publish ? L"DATA-READ-ONLY" : L"probe-only",
        mLuns[Index].BlockSize, mLuns[Index].LastLba,
        DivU64x32 ((UINT64)(mLuns[Index].LastLba + 1) * mLuns[Index].BlockSize, 1048576));
    }
  }
}

STATIC BOOLEAN AnyPublishedLun(VOID)
{
  UINTN Index;
  for (Index = 0; Index < UFS_MAX_LUN; ++Index) {
    if (mLuns[Index].Publish) {
      return TRUE;
    }
  }
  return FALSE;
}

EFI_STATUS
EFIAPI
T1101UfsEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_STATUS Status;
  EFI_EVENT  ReportEvent;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  Status = gBS->CreateEventEx (
                  EVT_NOTIFY_SIGNAL, TPL_CALLBACK, ReportOnReadyToBoot,
                  NULL, &gEfiEventReadyToBootGuid, &ReportEvent
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "T1101 UFS: ReadyToBoot event: %r\n", Status));
  }

  mInitStatus = OpenTransport ();
  DEBUG ((DEBUG_INFO, "T1101 UFS: HCS=%08x HCE=%x open=%r\n",
    mInitialHcs, mInitialHce, mInitStatus));
  if (EFI_ERROR (mInitStatus)) {
    return mInitStatus;
  }

  ProbeLuns ();
  SelectDataLun ();
  InstallLuns ();
  if (!AnyPublishedLun ()) {
    CloseTransport ();
  }
  return EFI_SUCCESS;
}
