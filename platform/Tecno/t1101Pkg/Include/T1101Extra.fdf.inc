  # T1101-specific subset of SiliciumPkg/Extra.fdf.inc.
  # The USB-gadget MassStorage application and UFPLoader/UFP firmware update
  # applications are omitted to save uncompressed FV space; T1101 storage work
  # uses the UFS/SCSI/BlockIo stack instead.

  INF MdeModulePkg/Universal/Acpi/BootGraphicsResourceTableDxe/BootGraphicsResourceTableDxe.inf
  INF MdeModulePkg/Universal/SetupBrowserDxe/SetupBrowserDxe.inf
  INF USE = AARCH64 SiliciumPkg/Drivers/KernelErrataPatcherDxe/KernelErrataPatcherDxe.inf

  INF MdeModulePkg/Application/BootManagerMenuApp/BootManagerMenuApp.inf
  INF PcBdsPkg/MsBootPolicy/MsBootPolicy.inf

  FILE FREEFORM = PCD (gSiliciumPkgTokenSpaceGuid.PcdLogoFile) {
    SECTION RAW = SiliciumPkg/Include/Resources/BootLogo.bmp
    SECTION UI = "BootLogo.bmp"
  }

  FILE FREEFORM = PCD (gSiliciumPkgTokenSpaceGuid.PcdNoBootOSFile) {
    SECTION RAW = SiliciumPkg/Include/Resources/NoBootOS.bmp
    SECTION UI = "NoBootOS.bmp"
  }
