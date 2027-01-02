##
#  Copyright (c) 2011 - 2022, ARM Limited. All rights reserved.
#  Copyright (c) 2014, Linaro Limited. All rights reserved.
#  Copyright (c) 2015 - 2020, Intel Corporation. All rights reserved.
#  Copyright (c) 2018, Bingxing Wang. All rights reserved.
#  Copyright (c) Microsoft Corporation.
#  Copyright (c) 2026, Project Silicium. All rights reserved.
#
#  SPDX-License-Identifier: BSD-2-Clause-Patent
#
#  TECNO MegaPad 11 (T1101) platform descriptor.
#  Derived from Project-Silicium/Mu-Silicium stonePkg (same MT6789 SoC).
#  Hardware values marked T1101 come from the T1101 stock firmware:
#  docs/hardware.md lists the source for each value.
##

################################################################################
#
# Defines Section - statements that will be processed to create a Makefile.
#
################################################################################
[Defines]
  PLATFORM_NAME                  = t1101
  PLATFORM_GUID                  = 3C33E082-F56A-49E4-8C5F-E034D9BB8DC7
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x00010005
  OUTPUT_DIRECTORY               = Build/t1101Pkg
  SUPPORTED_ARCHITECTURES        = AARCH64
  BUILD_TARGETS                  = RELEASE|DEBUG
  SKUID_IDENTIFIER               = DEFAULT
  FLASH_DEFINITION               = t1101Pkg/t1101.fdf
  USE_CUSTOM_DISPLAY_DRIVER      = 0

!include MT6789Pkg/MT6789Pkg.dsc.inc

[PcdsFixedAtBuild]
  #
  # DDR Memory: LK memory map (T1101 stock DTB: /memory 0x40000000 + 0x40000000 placeholder;
  # actual DRAM size is probed from the EMI registers by RamManagerLib).
  #
  gArmTokenSpaceGuid.PcdSystemMemoryBase|0x40000000

  #
  # UEFI Stack
  #
  gArmPlatformTokenSpaceGuid.PcdCPUCoresStackBase|0x40200000
  gArmPlatformTokenSpaceGuid.PcdCPUCorePrimaryStackSize|0x40000

  #
  # Storage: T1101 is UFS (owner statement; stock DTB /soc/ufshci@11270000,
  # fstab sysfs 11270000.ufshci). PcdStorageIsEMMC is FALSE.
  # No UFS driver is enabled in this first-boot image yet.
  #
  gMediaTekPkgTokenSpaceGuid.PcdStorageIsEMMC|FALSE

  #
  # SMBIOS
  #
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemManufacturer|"TECNO"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemModel|"MegaPad 11"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemRetailModel|"t1101"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemRetailSku|"T1101"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemBoardModel|"T1101"

  #
  # Simple Frame Buffer: 1200x1920 panel (T1101 stock DTBO).
  #
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferWidth|1200
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferHeight|1920
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferColorDepth|32

[LibraryClasses]
  #
  # Memory Libraries
  #
  MemoryMapLib|t1101Pkg/Library/MemoryMapLib/MemoryMapLib.inf

  #
  # Input Libraries
  #
  KeypadDeviceLib|t1101Pkg/Library/KeypadDeviceLib/KeypadDeviceLib.inf

  #
  # SCSI/UFS stack support (not mapped by Mu-Silicium's phone-oriented DSC)
  #
  UefiScsiLib|MdePkg/Library/UefiScsiLib/UefiScsiLib.inf

[Components]
  #
  # Input
  #
  SiliciumPkg/Drivers/KeypadDxe/KeypadDxe.inf
  SiliciumPkg/Drivers/KeypadDeviceDxe/KeypadDeviceDxe.inf

  #
  # UFS storage stack (read/enumeration stage; no platform write logic)
  #
  t1101Pkg/Drivers/Mt6789UfsHcDxe/Mt6789UfsHcDxe.inf
  t1101Pkg/Drivers/T1101AcpiDxe/T1101AcpiDxe.inf
  MdeModulePkg/Bus/Ufs/UfsPassThruDxe/UfsPassThruDxe.inf
  MdeModulePkg/Bus/Scsi/ScsiBusDxe/ScsiBusDxe.inf
  MdeModulePkg/Bus/Scsi/ScsiDiskDxe/ScsiDiskDxe.inf
