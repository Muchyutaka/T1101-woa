#include <Library/MemoryMapLib.h>

// T1101 memory map for the first UEFI boot.
//
// Tags: [V] = verified from the T1101 stock ROM, [I] = inferred / working
// assumption, [U] = unknown / unverified. Details: docs/hardware.md.
//
// Findings from the stock ROM used here:
//   * [V] Stock DTB /memory: base 0x40000000, size 0x40000000 (1 GiB placeholder;
//         real DRAM size is not stated by the DTB).
//   * [V] Stock DTB /reserved-memory has one child, ssmr-reserved-cma_memory
//         (shared-dma-pool, size 0x10000000, alignment 0x1000000) with NO reg
//         address. No TEE/BL31/GenieZone carveout addresses exist in the DTB.
//   * [U] Framebuffer: the stock DTB /chosen atag,videolfb values
//         (fb_base 0x7E605000, vramSize 0x01BE0000) come with a placeholder
//         panel name nt36672e_... that is not a T1101 panel (T1101 panels are
//         jd9366ts / icnl9951r). The same values appear in vendor_boot-debug.
//         LK has "vm_framebuffer" / "fb_mblock query failed" / "mt_get_tempfb_addr"
//         strings, so LK locates/allocates the framebuffer at runtime; no fixed
//         address, size or stride could be proven from the ROM. The entry below
//         keeps the stock DTB value only so SimpleFbDxe has a region; treat the
//         base, size and the 1200-pixel stride as UNVERIFIED.
//   * [I] "UEFI FD", "UEFI Stack", "DXE Heap": low-DRAM layout (0x40000000 FD,
//         0x40200000 stack, 0x40280000 heap, 60 MiB) taken from the reference
//         MT6789 Mu-Silicium platform; it does not overlap any address named in
//         the stock DTB, but unknown TEE/BL31 carveouts could still collide.
//   * [V] MMIO ranges below come from the stock vendor_boot.dtb nodes.
//   * T1101 storage is UFS (/soc/ufshci@11270000); no storage driver is built
//     into this image, only the UFSHCI MMIO range is described.
//
// NO_XIAOMI_VALUES: none of stone's display/TEE/SCP/SSPM carveouts are copied.

STATIC
EFI_MEMORY_REGION_DESCRIPTOR
gMemoryDescriptor[] = {
  // Name, Address, Length, HobOption, ResourceType, ResourceAttribute, MemoryType, ArmAttribute

  // DDR Regions
  {"UEFI FD",            0x40000000, 0x00200000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},
  {"UEFI Stack",         0x40200000, 0x00040000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},
  {"DXE Heap",           0x40280000, 0x03C00000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK},
  // [U] framebuffer from stock DTB atag (placeholder panel) - unverified
  {"Display Reserved",   0x7E605000, 0x01BE0000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_THROUGH},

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
  {"UFSHCI",             0x11270000, 0x00002300, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC-0",             0x11230000, 0x00010000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC-1",             0x11240000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC Top-0",         0x11F50000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC Top-1",         0x11EF0000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Display OVL",        0x14005000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}
};

VOID
GetMemoryMap (
  OUT EFI_MEMORY_REGION_DESCRIPTOR **MemoryDescriptor,
  OUT UINT8                         *MemoryDescriptorCount)
{
  // Pass Data
  *MemoryDescriptor      = gMemoryDescriptor;
  *MemoryDescriptorCount = ARRAY_SIZE (gMemoryDescriptor);
}
