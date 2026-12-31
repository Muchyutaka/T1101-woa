//
// Copyright (c) 2012 - 2013, ARM Limited. All rights reserved.
// Copyright (c) 2026, Project Silicium. All rights reserved.
//
// SPDX-License-Identifier: BSD-2-Clause-Patent
//

#include <AsmMacroLib.h>

#include <Library/ArmLib.h>

//
// T1101: the arm64 boot protocol hands the live LK-patched FDT in x0.
// Save it before the SEC entry code clobbers x0 (EL1_OR_EL2). The value is
// read back by T1101ApplyRuntimeFramebuffer() in MemoryMapLib.
//
ASM_FUNC (PlatformAssemblyInitialize)
  ldr   x8, =0x43F00000
  str   x0, [x8]
  ret
