/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * T1101 read-only UFSHCI 2.0 probe.
 *
 * Reuses the link left active by LK; never resets the device, never issues
 * UIC/PHY/query/write commands, and never assumes a LUN or sector geometry.
 * Probes TEST UNIT READY, INQUIRY and READ CAPACITY10 on LUN 0..7 using the
 * proven polling UTRD/UPIU layout from the SAN MT6789 reference stack.
 */
#include <PiDxe.h>
#include <Guid/EventGroup.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/IoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Library/UefiLib.h>

#define HC            0x11270000U
#define DMA_PAGES     18U
#define DMA_BYTES     (DMA_PAGES * 4096U)
#define CMD_OFFSET    4096U
#define DATA_OFFSET   8192U
#define RESP_OFFSET   128U
#define PRDT_OFFSET   256U
#define CMD_BYTES     272U

STATIC UINT8  *mDma;
STATIC UINT8  *mTrd;
STATIC UINT8  *mCmd;
STATIC UINT8  *mResp;
STATIC UINT8  *mData;
STATIC UINT64  mBus;
STATIC UINT32  mOldBase, mOldBaseHigh, mOldRun, mOldIe;
STATIC UINT8   mTag;
STATIC BOOLEAN mSwapped;

STATIC UINT32 R(UINT32 Offset) { return MmioRead32 (HC + Offset); }
STATIC VOID W(UINT32 Offset, UINT32 Value)
{
  MmioWrite32 (HC + Offset, Value);
  __asm__ volatile ("dsb sy" ::: "memory");
}
STATIC VOID Le32(UINT8 *P, UINT32 V)
{
  UINT32 I;
  for (I = 0; I < 4; ++I) P[I] = (UINT8)(V >> (I * 8));
}
STATIC VOID Be32(UINT8 *P, UINT32 V)
{
  UINT32 I;
  for (I = 0; I < 4; ++I) P[I] = (UINT8)(V >> ((3 - I) * 8));
}
STATIC UINT32 Be32Read(CONST UINT8 *P)
{
  return ((UINT32)P[0] << 24) | ((UINT32)P[1] << 16) | ((UINT32)P[2] << 8) | P[3];
}
STATIC BOOLEAN Wait(UINT32 Offset, UINT32 Mask, UINT32 Value, UINTN Polls)
{
  while (Polls--) {
    if ((R (Offset) & Mask) == Value) return TRUE;
    gBS->Stall (100);
  }
  return FALSE;
}

/* UFSHCI 2.0 UTRD (32 B) + Command UPIU (256 B) + PRDT (16 B). */
STATIC BOOLEAN Build(UINT8 Lun, CONST UINT8 Cdb[16], UINT32 Bytes)
{
  UINT32 Blocks;
  UINTN  I;

  if (!mTrd || !mCmd || Bytes > 65536) return FALSE;
  switch (Cdb[0]) {
    case 0x00: if (Bytes) return FALSE; break;                /* TEST UNIT READY */
    case 0x12: if (Bytes < 36 || Bytes != Cdb[4]) return FALSE; break; /* INQUIRY */
    case 0x25: if (Bytes != 8) return FALSE; break;           /* READ CAPACITY10 */
    case 0x28:                                                /* READ10 (unused here) */
      Blocks = ((UINT32)Cdb[7] << 8) | Cdb[8];
      if (!Blocks || !Bytes || (Bytes % Blocks) != 0 || (Bytes / Blocks) < 512) return FALSE;
      break;
    default:
      return FALSE;
  }

  ZeroMem (mTrd, 32);
  ZeroMem (mCmd, CMD_BYTES);
  ZeroMem (mResp, 64);
  if (Bytes) ZeroMem (mData, 65536);

  Le32 (mTrd + 0,  0x11000000U | (Bytes ? 0x04000000U : 0));
  Le32 (mTrd + 8,  15);
  Le32 (mTrd + 16, (UINT32)(mBus + CMD_OFFSET));
  Le32 (mTrd + 20, (UINT32)((mBus + CMD_OFFSET) >> 32));
  Le32 (mTrd + 24, ((RESP_OFFSET / 4U) << 16) | 16U);
  Le32 (mTrd + 28, (64U << 16) | (Bytes ? 1U : 0U));

  mCmd[0] = 1;
  mCmd[1] = Bytes ? 0x41 : 1;
  mCmd[2] = Lun;
  mCmd[3] = mTag++;
  Be32 (mCmd + 12, Bytes);
  CopyMem (mCmd + 16, Cdb, 16);
  if (Bytes) {
    Le32 (mCmd + PRDT_OFFSET,     (UINT32)(mBus + DATA_OFFSET));
    Le32 (mCmd + PRDT_OFFSET + 4, (UINT32)((mBus + DATA_OFFSET) >> 32));
    Le32 (mCmd + PRDT_OFFSET + 12, Bytes - 1);
  }

  WriteBackDataCacheRange (mDma, DMA_BYTES);
  MemoryFence ();
  return TRUE;
}

/* Returns 1 GOOD, -1 UNIT ATTENTION (sense key 6), 0 failure/malformed. */
STATIC INTN Decode(VOID)
{
  UINT16 Segment, Sense;
  UINT8  Key;

  InvalidateDataCacheRange (mDma, DMA_BYTES);
  Key = 0xff;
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
  if (mResp[7] == 0) return (mResp[6] == 0 && Sense == 0) ? 1 : 0;
  if (mResp[7] != 2 || Sense < 8) return 0;
  if (mResp[41] > Sense - 8) return 0;
  Key = mResp[36] & 15;
  if ((mResp[34] & 0x7f) == 0x70 || (mResp[34] & 0x7f) == 0x71) Key = mResp[36] & 15;
  else if ((mResp[34] & 0x7f) == 0x72 || (mResp[34] & 0x7f) == 0x73) Key = mResp[35] & 15;
  else return 0;
  return (Key == 6) ? -1 : 0;
}

STATIC EFI_STATUS Send(UINT8 Lun, CONST UINT8 Cdb[16], UINT32 Bytes)
{
  if (!Build (Lun, Cdb, Bytes)) return EFI_INVALID_PARAMETER;
  W (0x58, 1);
  if (!Wait (0x58, 1, 0, 20000)) return EFI_TIMEOUT;
  W (0x20, 1);
  return EFI_SUCCESS;
}

STATIC EFI_STATUS Open(VOID)
{
  EFI_STATUS Status;
  EFI_PHYSICAL_ADDRESS Base;

  if (R (8) != 0x200 || !(R (0x34) & 1) || (R (0x30) & 15) != 15 ||
      R (0x58) || R (0x78)) {
    return EFI_NOT_READY;
  }
  Status = gBS->AllocatePages (AllocateAnyPages, EfiBootServicesData, DMA_PAGES, &Base);
  if (EFI_ERROR (Status)) return Status;
  if (Base > 0xffffffffULL - DMA_BYTES) {
    gBS->FreePages (Base, DMA_PAGES);
    return EFI_UNSUPPORTED;
  }
  mBus  = Base;
  mDma  = (UINT8 *)(UINTN)Base;
  mTrd  = mDma;
  mCmd  = mDma + CMD_OFFSET;
  mResp = mCmd + RESP_OFFSET;
  mData = mDma + DATA_OFFSET;
  ZeroMem (mDma, DMA_BYTES);
  WriteBackDataCacheRange (mDma, DMA_BYTES);

  mOldBase = R (0x50);
  mOldBaseHigh = R (0x54);
  mOldRun  = R (0x60);
  mOldIe   = R (0x24);
  W (0x24, 0);
  W (0x60, 0);
  if (!Wait (0x60, 1, 0, 1000)) {
    W (0x24, mOldIe);
    W (0x60, mOldRun);
    return EFI_TIMEOUT;
  }
  W (0x50, (UINT32)mBus);
  W (0x54, (UINT32)(mBus >> 32));
  mSwapped = TRUE;
  W (0x60, 1);
  return EFI_SUCCESS;
}

STATIC BOOLEAN Close(VOID)
{
  if (mSwapped) {
    if (!Wait (0x58, MAX_UINT32, 0, 20000)) return FALSE;
    W (0x60, 0);
    if (!Wait (0x60, 1, 0, 1000)) return FALSE;
    W (0x50, mOldBase);
    W (0x54, mOldBaseHigh);
    W (0x60, mOldRun);
    W (0x24, mOldIe);
    mSwapped = FALSE;
  }
  if (mDma) gBS->FreePages ((EFI_PHYSICAL_ADDRESS)(UINTN)mDma, DMA_PAGES);
  mDma = NULL;
  return TRUE;
}

EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_STATUS Status;
  UINT8      Lun, Cdb[16], Retry;
  INTN       Decoded;
  UINT32     LastLba, BlockSize;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  Print (L"T1101 UFS PROBE: HCS=%08x HCE=%x IS=%08x PA=%08x DL=%08x\r\n",
    R (0x30), R (0x34), R (0x20), R (0x38), R (0x3c));
  Status = Open ();
  if (EFI_ERROR (Status)) {
    Print (L"T1101 UFS PROBE: open failed %r\r\n", Status);
    return Status;
  }

  for (Lun = 0; Lun < 8; ++Lun) {
    ZeroMem (Cdb, sizeof (Cdb));
    for (Retry = 0; Retry < 3; ++Retry) {
      Status = Send (Lun, Cdb, 0);
      if (EFI_ERROR (Status)) break;
      Decoded = Decode ();
      Print (L"T1101 UFS LUN%u TUR OCS=%02x UPIU=%02x SCSI=%02x dec=%d\r\n",
        Lun, mTrd[8], mResp[0], mResp[7], (INT32)Decoded);
      if (Decoded == 1) break;
    }
    if (EFI_ERROR (Status) || Decoded != 1) continue;

    ZeroMem (Cdb, sizeof (Cdb));
    Cdb[0] = 0x12; Cdb[4] = 36;
    Status = Send (Lun, Cdb, 36);
    if (EFI_ERROR (Status) || Decode () != 1) continue;
    Print (L"T1101 UFS LUN%u INQUIRY: %.8a / %.16a\r\n",
      Lun, (CHAR8 *)mData + 8, (CHAR8 *)mData + 16);

    ZeroMem (Cdb, sizeof (Cdb));
    Cdb[0] = 0x25;
    Status = Send (Lun, Cdb, 8);
    if (EFI_ERROR (Status) || Decode () != 1) continue;
    LastLba = Be32Read (mData);
    BlockSize = Be32Read (mData + 4);
    Print (L"T1101 UFS LUN%u CAPACITY: block=%u last_lba=%u bytes=%llu\r\n",
      Lun, BlockSize, LastLba, (UINT64)(LastLba + 1) * BlockSize);
  }

  if (!Close ()) return EFI_DEVICE_ERROR;
  Print (L"T1101 UFS PROBE: done (read-only, LK link preserved)\r\n");
  return EFI_SUCCESS;
}
