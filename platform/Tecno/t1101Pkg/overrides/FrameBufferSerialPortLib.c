#include <Library/BaseMemoryLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/MemoryMapHelperLib.h>
#include <Library/SerialPortLib.h>
#include <Library/TimerLib.h>

#include "FrameBuffer.h"
#include "Font.h"

// LK enables OVL per-pixel alpha on the framebuffer layer. The upstream
// default background has alpha 0; use opaque black for rendered cells.
#undef BG_COLOR
#define BG_COLOR 0xFF000000U

//
// Frame Buffer Memory
//
STATIC EFI_PHYSICAL_ADDRESS mFbBase   = 0;
STATIC UINTN                mFbStride = 0;
STATIC UINTN                mFbLength = 0;

//
// T1101: OVL0_L0_PITCH is at OVL0 + 0x044 (not 0x034, which is the color-key
// register). LK aligns the pixel width to MTK_FB_ALIGNMENT = 32, so the real
// byte pitch is normally ALIGN(1200, 32) * 4 = 4864 rather than 4800.
//
STATIC
UINTN
T1101GetFrameBufferStride (
  VOID
  )
{
  UINT32  PitchBytes;

  PitchBytes = (*(volatile UINT32 *)(UINTN)(0x14005000ULL + 0x044)) & 0xFFFFu;

  if ((PitchBytes >= (UINT32)(FB_WIDTH * FB_BPP)) &&
      (PitchBytes <= (UINT32)(FB_WIDTH * FB_BPP * 2))) {
    return PitchBytes;
  }

  return ((FB_WIDTH + 31) & ~31) * FB_BPP;
}

//
// Frame Buffer Position
//
STATIC       EFI_FRAME_BUFFER_POSITION *mCurrentPosition = NULL;
STATIC CONST EFI_FRAME_BUFFER_POSITION  mMaxPosition = {
  FB_WIDTH  / CELL_WIDTH,
  FB_HEIGHT / CELL_HEIGHT
};

//
// Glyph Font
//
STATIC UINT8 mFontScale = 1;

STATIC
VOID
DrawRow (
  IN UINT8 *RowPtr,
  IN UINT8  Bits)
{
#if FB_BPP == 4
  // Set Destination Pointer
  UINT32 *DestPtr = (UINT32 *)RowPtr;

  // Go through each Column
  for (UINT8 Column = 0; Column < CELL_WIDTH; Column++) {
    // Set Column Color
    UINT32 ColumnColor = (Column < FONT_WIDTH && ((Bits >> Column) & 1)) ? FG_COLOR : BG_COLOR;

    // Draw Column
    for (UINT8 i = 0; i < mFontScale; i++) {
      DestPtr[Column * mFontScale + i] = ColumnColor;
    }
  }
#else
  // Set Destination Pointer
  UINT8 *DestPtr = RowPtr;

  // Go through each Column
  for (UINT8 Column = 0; Column < CELL_WIDTH; Column++) {
    // Set Column Color
    UINT32 ColumnColor = (Column < FONT_WIDTH && ((Bits >> Column) & 1)) ? FG_COLOR : BG_COLOR;

    // Go through each Scale Increment
    for (UINT8 i = 0; i < mFontScale; i++) {
      // Go through each Pixel Byte
      for (UINT8 j = 0; j < FB_BPP; j++) {
        // Set Color
        UINT8 Color = (UINT8)(ColumnColor >> (j * 8));

        // Draw Color
        DestPtr[j] = Color;
      }

      // Increase Destination Pointer
      DestPtr += FB_BPP;
    }
  }
#endif
}

STATIC
VOID
DrawGlyph (
  IN CONST UINT8 *Glyph,
  IN UINT32       XPos,
  IN UINT32       YPos)
{
  // Set Cell Dimension
  UINTN CellWidth  = (UINTN)CELL_WIDTH  * mFontScale;
  UINTN CellHeight = (UINTN)CELL_HEIGHT * mFontScale;

  // Set Glyph Offsets
  UINTN GlyphHortOffset = (XPos * CellWidth  * FB_BPP);
  UINTN GlyphVertOffset = (YPos * CellHeight * mFbStride);

  // Set Frame Buffer Pointers
  UINT8 *Base   = (UINT8 *)(UINTN)mFbBase;
  UINT8 *RowPtr = Base + GlyphHortOffset + GlyphVertOffset;

  // Go through each Row
  for (UINTN Row = 0; Row < FONT_HEIGHT; Row++) {
    for (UINT8 i = 0; i < mFontScale; i++) {
      // Draw Row
      DrawRow (RowPtr, Glyph[Row]);

      // Increase Row Pointer
      RowPtr += mFbStride;
    }
  }
}

STATIC
VOID
AdvanceNewLine (VOID)
{
  // Wait
  MicroSecondDelay (FB_DELAY_US);

  // Reset X Position
  mCurrentPosition->XPos = 0;

  // Increase Y Position
  mCurrentPosition->YPos++;

  // Verify Y Position
  if (mCurrentPosition->YPos >= (mMaxPosition.YPos / mFontScale)) {
    // Clear Frame Buffer
    ZeroMem ((VOID *)(UINTN)mFbBase, mFbLength);

    // Reset Y Position Position
    mCurrentPosition->YPos = 0;
  }
}

STATIC
VOID
WriteCharacter (IN UINT8 Character)
{
  // Handle Control Characters
  if (Character == '\n') {
    AdvanceNewLine ();
    return;
  } else if (Character == '\r') {
    mCurrentPosition->XPos = 0;
    return;
  }

  // Skip Unsupported Characters
  if (Character >= GLYPH_COUNT + GLYPH_FIRST || Character < GLYPH_FIRST) {
    return;
  }

  // Skip leading Spaces
  if (mCurrentPosition->XPos == 0 && Character == ' ') {
    return;
  }

  // Set Glyph Font
  STATIC CONST UINT8 GlyphFont[GLYPH_COUNT][FONT_HEIGHT] = GLYPH_FONT;

  // Draw Glyph
  DrawGlyph (
    GlyphFont[Character - GLYPH_FIRST],
    mCurrentPosition->XPos,
    mCurrentPosition->YPos
  );

  // Increase X Position
  mCurrentPosition->XPos++;

  // Advance to New Line
  if (mCurrentPosition->XPos >= (mMaxPosition.XPos / mFontScale)) {
    AdvanceNewLine ();
  }
}

UINTN
EFIAPI
SerialPortWrite (
  IN UINT8 *Buffer,
  IN UINTN  NumberOfBytes)
{
  // Verify Frame Buffer Base Address
  if (mFbBase == 0) {
    return 0;
  }

  // Write Characters
  for (UINTN i = 0; i < NumberOfBytes; i++) {
    WriteCharacter (Buffer[i]);
  }

  // Flush Cache
  WriteBackInvalidateDataCacheRange ((VOID *)(UINTN)mFbBase, mFbLength);

  return NumberOfBytes;
}

UINTN
EFIAPI
SerialPortRead (
  OUT UINT8 *Buffer,
  IN  UINTN  NumberOfBytes)
{
  return 0;
}

BOOLEAN
EFIAPI
SerialPortPoll (VOID)
{
  return FALSE;
}

EFI_STATUS
EFIAPI
SerialPortSetControl (IN UINT32 Control)
{
  return EFI_UNSUPPORTED;
}

EFI_STATUS
EFIAPI
SerialPortGetControl (OUT UINT32 *Control)
{
  return EFI_UNSUPPORTED;
}

EFI_STATUS
EFIAPI
SerialPortSetAttributes (
  IN OUT UINT64             *BaudRate,
  IN OUT UINT32             *ReceiveFifoDepth,
  IN OUT UINT32             *Timeout,
  IN OUT EFI_PARITY_TYPE    *Parity,
  IN OUT UINT8              *DataBits,
  IN OUT EFI_STOP_BITS_TYPE *StopBits)
{
  return EFI_UNSUPPORTED;
}

STATIC
UINT8
CalculateFontScale (VOID)
{
  // Calculate Max Dimension
  UINTN MaxWidth  = FB_WIDTH  / (CELL_WIDTH  * MIN_COLS);
  UINTN MaxHeight = FB_HEIGHT / (CELL_HEIGHT * MIN_ROWS);

  // Calculate Scale
  UINT8 Scale = MIN (MaxWidth, MaxHeight);

  // Return Scale
  return Scale != 0 ? Scale : 1;
}

EFI_STATUS
EFIAPI
SerialPortInitialize (VOID)
{
  EFI_STATUS                   Status;
  EFI_MEMORY_REGION_DESCRIPTOR FbRegion;

  // Locate Frame Buffer Memory Region
  Status = LocateMemoryRegionByName ("Display Reserved", &FbRegion);
  if (EFI_ERROR (Status)) {
    Status = LocateMemoryRegionByName ("Display_Reserved", &FbRegion);
    if (EFI_ERROR (Status)) {
      return EFI_NOT_FOUND;
    }
  }

  // Save Frame Buffer Base Address
  mFbBase = FbRegion.Address;

  // Use the live OVL pitch. The region length may include LK's multi-buffer
  // vram allocation; the visible console only needs pitch * height.
  mFbStride = T1101GetFrameBufferStride ();
  mFbLength = mFbStride * FB_HEIGHT;

  // Get Current Position
  mCurrentPosition = (EFI_FRAME_BUFFER_POSITION *)(UINTN)(mFbBase + FbRegion.Length - sizeof (EFI_FRAME_BUFFER_POSITION));

  // Set Font Scale
  mFontScale = CalculateFontScale ();

  return EFI_SUCCESS;
}
