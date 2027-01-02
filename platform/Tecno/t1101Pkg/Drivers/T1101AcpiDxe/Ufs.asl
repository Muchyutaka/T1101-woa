/*
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * T1101 / MT6789 UFSHCI ACPI device.
 * The MediaTek UFS controller is at 0x11270000 (0x2300 bytes) with GIC
 * SPI 137 (GSI 169).  Windows inbox storufs.sys binds to the ACPI class
 * compatible ID CC_010901; MEDT0002 is the MediaTek hardware ID.
 */
DefinitionBlock ("", "SSDT", 2, "MTK   ", "MT6789U", 0x00000039)
{
    Scope (\_SB)
    {
        Device (UFS0)
        {
            Name (_HID, "MEDT0002")
            Name (_CID, "CC_010901")
            Name (_CLS, Package (0x03) { 0x01, 0x09, 0x01 })
            Name (_UID, Zero)
            Name (_CCA, Zero)
            Name (_STA, 0x0F)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x11270000, 0x00002300)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 169 }
            })
        }
    }
}
