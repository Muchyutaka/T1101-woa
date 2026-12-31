#include <Library/MemoryMapLib.h>

// T1101 memory map for the first UEFI boot.
//
// Tags: [V] verified from the T1101 stock ROM, [I] inferred / working
// assumption, [U] unknown / unverified. Details: docs/hardware.md.
//
// Framebuffer discovery (this build), in order:
//   0. OVL0_L0_ADDR (0x14005F40): the live framebuffer physical address LK
//      programmed into the display hardware (same source as the MT6789
//      U-Boot/diagnostic ports). RDMA0_MEM_ADDR (0x1400702C) is a fallback.
//      OVL0_L0_PITCH is at 0x14005044 (NOT 0x34, which is SRCKEY);
//      SRC_SIZE is at 0x14005038.
//   1. The live LK-patched FDT passed in x0 (saved to T1101_DTB_SCRATCH),
//      falling back to the vendor_boot header DTB address 0x47C80000.
//   2. The static placeholder entry (0x7E605000) as last resort.
//
// The DEBUG on-screen log uses FrameBufferSerialPortLib, which upstream
// hardcodes width*4 as its stride. The T1101 override reads the same OVL
// pitch register because LK aligns 1200 px to 1216 px (4864 bytes).

#define T1101_DTB_SCRATCH   0x43F00000ULL
#define T1101_DTB_FALLBACK  0x47C80000ULL

//
// MT6789 display OVL0 (from the stock DTB: disp_ovl0@14005000).
// LK initializes OVL0 -> RDMA0 -> DSI0 and leaves the live framebuffer
// physical address in the layer-0 address register. This is the same source
// the MT6789 U-Boot port reads (drivers/video/mediatek/mtk_disp_g99.c).
//
#define T1101_OVL0_BASE        0x14005000ULL
#define T1101_OVL0_L0_ADDR     0x0F40u
#define T1101_OVL0_L0_PITCH    0x0044u
#define T1101_OVL0_L0_SRC_SIZE 0x0038u
#define T1101_RDMA0_BASE       0x14007000ULL
#define T1101_RDMA0_MEM_ADDR   0x002Cu

STATIC
UINT32
T1101Mmio32 (
  IN UINT64  Addr
  )
{
  return *(volatile UINT32 *)(UINTN)Addr;
}

STATIC
BOOLEAN
T1101FbAddrPlausible (
  IN UINT64  Addr
  )
{
  // DRAM on this SoC starts at 0x40000000; LK mblock reserves below 4 GiB.
  return (Addr >= 0x40000000ULL) && (Addr < 0x100000000ULL);
}

STATIC
UINT32
T1101Be32 (
  IN CONST UINT8  *P
  )
{
  return ((UINT32)P[0] << 24) | ((UINT32)P[1] << 16) |
         ((UINT32)P[2] << 8)  |  (UINT32)P[3];
}

STATIC
UINT64
T1101Read64 (
  IN UINT64  Addr
  )
{
  return *(volatile UINT64 *)(UINTN)Addr;
}

STATIC
BOOLEAN
T1101NameIs (
  IN CONST CHAR8  *Name,
  IN CONST CHAR8  *Wanted
  )
{
  while (*Wanted != 0) {
    if (*Name != *Wanted) {
      return FALSE;
    }
    Name++;
    Wanted++;
  }
  return *Name == 0;
}

//
// Minimal FDT /chosen property scan. Reads the unique atag,videolfb-*
// properties without needing libfdt. Returns TRUE if a framebuffer was found.
//
STATIC
BOOLEAN
T1101FdtFramebuffer (
  IN  UINT64  FdtAddr,
  OUT UINT64  *FbBase,
  OUT UINT64  *FbSize
  )
{
  CONST UINT8  *Fdt;
  UINT32        TotalSize;
  UINT32        OffStruct;
  UINT32        OffStrings;
  CONST UINT8  *Strings;
  UINT32        P;
  UINT64        Base;
  UINT64        Size;

  if (FdtAddr == 0) {
    return FALSE;
  }

  Fdt = (CONST UINT8 *)(UINTN)FdtAddr;
  if (T1101Be32 (Fdt) != 0xD00DFEED) {
    return FALSE;
  }

  TotalSize  = T1101Be32 (Fdt + 4);
  OffStruct  = T1101Be32 (Fdt + 8);
  OffStrings = T1101Be32 (Fdt + 12);
  if ((TotalSize < 40) || (TotalSize > 0x400000) ||
      (OffStruct >= TotalSize) || (OffStrings >= TotalSize)) {
    return FALSE;
  }

  Strings = Fdt + OffStrings;
  Base    = 0;
  Size    = 0;
  P       = OffStruct;

  while ((P + 4) <= TotalSize) {
    UINT32  Token;

    Token = T1101Be32 (Fdt + P);
    P += 4;

    if (Token == 1) {
      // BEGIN_NODE: skip the null-terminated, 4-byte-padded node name.
      while ((P < TotalSize) && (Fdt[P] != 0)) {
        P++;
      }
      P++;
      P = (P + 3) & ~3u;
    } else if (Token == 2) {
      // END_NODE: continue; properties are globally unique enough here.
      continue;
    } else if (Token == 3) {
      UINT32        Len;
      UINT32        NameOff;
      CONST UINT8  *Data;
      CONST CHAR8  *Name;

      if ((P + 8) > TotalSize) {
        break;
      }

      Len     = T1101Be32 (Fdt + P);
      NameOff = T1101Be32 (Fdt + P + 4);
      P      += 8;

      if ((Len > TotalSize) || ((P + Len) > TotalSize) ||
          (OffStrings + NameOff >= TotalSize)) {
        break;
      }

      Data = Fdt + P;
      Name = (CONST CHAR8 *)(Strings + NameOff);

      if (T1101NameIs (Name, "atag,videolfb-fb_base_l") && (Len >= 4)) {
        Base = (Base & 0xFFFFFFFF00000000ULL) | T1101Be32 (Data);
      } else if (T1101NameIs (Name, "atag,videolfb-fb_base_h") && (Len >= 4)) {
        Base = (Base & 0x00000000FFFFFFFFULL) |
               ((UINT64)T1101Be32 (Data) << 32);
      } else if (T1101NameIs (Name, "atag,videolfb-vramSize") && (Len >= 4)) {
        Size = T1101Be32 (Data);
      }

      P += (Len + 3) & ~3u;
    } else if (Token == 4) {
      // NOP
      continue;
    } else if (Token == 9) {
      // END
      break;
    } else {
      break;
    }
  }

  if ((Base == 0) || (Size == 0)) {
    return FALSE;
  }

  *FbBase = Base;
  *FbSize = Size;
  return TRUE;
}

STATIC
EFI_MEMORY_REGION_DESCRIPTOR
gMemoryDescriptor[] = {
  // Name, Address, Length, HobOption, ResourceType, ResourceAttribute, MemoryType, ArmAttribute

  // DDR Regions
  {"UEFI FD",            0x40000000, 0x00200000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},
  {"UEFI Stack",         0x40200000, 0x00040000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},
  {"DXE Heap",           0x40280000, 0x03C00000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK},
  // [U] fallback only: static DTB atag placeholder; overridden at runtime from
  // the live LK-patched FDT when it can be found.
  {"Display Reserved",   0x7E605000, 0x01BE0000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_THROUGH},
  // x0 (live FDT pointer) saved by PlatformAssemblyInitialize.
  {"T1101 DTB Scratch",  0x43F00000, 0x00010000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_BACK},
  // Vendor boot DTB load address region (dtb_addr 0x47C80000). This is DRAM,
  // not an MMIO device: reserve it so the RAM manager does not reuse it.
  {"LK DTB",             0x47C00000, 0x00100000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_BACK},

  // Register Regions
  {"GIC Distributor",    0x0C000000, 0x00040000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"GIC Redistributors", 0x0C040000, 0x00200000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Top Ck Gen",         0x10000000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Infra Cfg AO",       0x10001000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Pinctrl",            0x10005000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"WatchDog Timer",     0x10007000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"AP Mixed",           0x1000C000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"PMIC Wrapper",       0x10026000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"EMI",                0x10219000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  // DTB reg size is 0x2300; ArmMmuLib requires page-aligned mapping lengths.
  {"UFSHCI",             0x11270000, 0x00003000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC-0",             0x11230000, 0x00010000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC-1",             0x11240000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC Top-0",         0x11F50000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC Top-1",         0x11EF0000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Display OVL",        0x14005000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Display RDMA0",      0x14007000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}
};

STATIC
VOID
T1101ApplyRuntimeFramebuffer (
  VOID
  )
{
  STATIC BOOLEAN  Done = FALSE;
  UINT64          FbBase;
  UINT64          FbSize;
  UINT64          SavedDtb;
  UINTN           Index;

  if (Done) {
    return;
  }
  Done = TRUE;

  FbBase = 0;
  FbSize = 0;

  // 0. Best source: the live OVL0 layer-0 address LK programmed into hardware.
  //    RDMA0_MEM_ADDR is a secondary source if OVL0 does not hold a valid PA.
  {
    UINT32  OvlAddr;
    UINT32  RdmaAddr;
    UINT32  Pitch;
    UINT32  SrcSize;
    UINT32  Width;
    UINT32  Height;

    OvlAddr  = T1101Mmio32 (T1101_OVL0_BASE + T1101_OVL0_L0_ADDR);
    RdmaAddr = T1101Mmio32 (T1101_RDMA0_BASE + T1101_RDMA0_MEM_ADDR);

    if (T1101FbAddrPlausible (OvlAddr)) {
      FbBase = OvlAddr;
    } else if (T1101FbAddrPlausible (RdmaAddr)) {
      FbBase = RdmaAddr;
    }

    if (FbBase != 0) {
      Pitch   = T1101Mmio32 (T1101_OVL0_BASE + T1101_OVL0_L0_PITCH) & 0xFFFFu;
      SrcSize = T1101Mmio32 (T1101_OVL0_BASE + T1101_OVL0_L0_SRC_SIZE);
      Width   = SrcSize & 0xFFFFu;
      Height  = (SrcSize >> 16) & 0xFFFFu;

      // Pitch is in bytes per line. Prefer pitch * panel height for the
      // mapped region length; otherwise use source width/height * 4.
      if ((Pitch >= 1200 * 4) && (Pitch <= 1920 * 4) &&
          (Height >= 480) && (Height <= 4096)) {
        FbSize = (UINT64)Pitch * Height;
      } else if ((Width >= 480) && (Width <= 4096) &&
                 (Height >= 480) && (Height <= 4096)) {
        FbSize = (UINT64)Width * Height * 4;
      }
    }
  }

  // 1. FDT pointer saved from x0 at the very first instruction.
  if (FbBase == 0) {
    SavedDtb = T1101Read64 (T1101_DTB_SCRATCH);
    if (T1101FdtFramebuffer (SavedDtb, &FbBase, &FbSize)) {
      // ok
    } else if (T1101FdtFramebuffer (T1101_DTB_FALLBACK, &FbBase, &FbSize)) {
      // 2. Vendor boot header DTB load address (dtb_addr = 0x47C80000).
    }
  }

  if (FbBase == 0) {
    return;
  }

  for (Index = 0; Index < ARRAY_SIZE (gMemoryDescriptor); Index++) {
    if (T1101NameIs (gMemoryDescriptor[Index].Name, "Display Reserved")) {
      gMemoryDescriptor[Index].Address = FbBase;
      if (FbSize != 0) {
        gMemoryDescriptor[Index].Length  = FbSize;
      }
      break;
    }
  }
}



VOID
GetMemoryMap (
  OUT EFI_MEMORY_REGION_DESCRIPTOR **MemoryDescriptor,
  OUT UINT8                         *MemoryDescriptorCount)
{
  UINTN  Index;

  T1101ApplyRuntimeFramebuffer ();

  // ArmMmuLib rejects mappings whose length is not 4 KiB aligned. DTB reg sizes
  // such as UFSHCI's 0x2300 and runtime-derived framebuffer lengths may not be
  // page multiples, so round every mapping length up. This does not change the
  // start address used by drivers.
  for (Index = 0; Index < ARRAY_SIZE (gMemoryDescriptor); Index++) {
    gMemoryDescriptor[Index].Length =
      (gMemoryDescriptor[Index].Length + 0xFFFULL) & ~0xFFFULL;
  }

  // Pass Data
  *MemoryDescriptor      = gMemoryDescriptor;
  *MemoryDescriptorCount = ARRAY_SIZE (gMemoryDescriptor);
}
