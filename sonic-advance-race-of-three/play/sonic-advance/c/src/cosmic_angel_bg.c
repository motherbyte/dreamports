// Cosmic Angel Zone's background: scrolls background 3 proportionally to the camera and shifts two 16-line bands
// horizontally by half the stage timer using HBlank DMA.
#include "cosmic_angel_bg.h"
#include "core.h"
#include "stage_init.h"
#include "time.h"
// (for the console's time: a division by the BIOS's stub at 0x080997E4, its swi and its way back, and a band's rows)
#ifdef MATCHING
#define DIV_TIME(num, denom)
#define BAND_TIME(at, startRow, table)
#else
#include "stack.h"
#define DIV_TIME(num, denom)                                                                                      \
  do {                                                                                                            \
    if (gba_clock_swi(0x080997E4, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK); \
  } while (0)
#define BAND_TIME(at, startRow, table) band_time((at), (startRow), (u32)(table))

/** The time of a band's 16 rows, from the first look at its first row, at `at`, to the instruction past them. */
static void band_time(u32 at, s32 startRow, u32 table) {
  s32 i;

  if (startRow < 0) {
    TIME(at, at, (at + 8) | 1);
  } else if (startRow > 159) {
    TIME(at, at + 4, (at + 24) | 1);
    return;
  } else {
    TIME(at, at + 6, (at + 8) | 1, table);
  }
  for (i = 1; i < 16; i++) {
    s32 row = startRow + i;
    if (row < 0) {
      TIME(at + 8, at + 18, (at + 8) | 1);
    } else if (row > 159) {
      TIME(at + 8, at + 22, (at + 24) | 1);
      return;
    } else {
      TIME(at + 8, at + 22, (at + 6) | 1);
      TIME(at + 6, at + 6, (at + 8) | 1, table);
    }
  }
  TIME(at + 8, at + 12, (at + 24) | 1);
}
#endif

s32 Div(s32 num, s32 denom);

/** StageBgUpdate_Zone6, 0x0803F3CC: sets background 3 scroll from the camera's position in the stage and fills the
 *  HBlank offset table with two counter-scrolling 16-line bands at rows 120 and 176 minus the vertical scroll. */
void StageBgUpdate_Zone6(s32 x, s32 y) {
  struct StageCamera *cam = &gStageCamera;
  const struct Collision *col;
  s32 scrollX, scrollY;
  u32 offsets;
  u32 *cursor;
  s32 startRow, i;

  x -= cam->unk10;
  y -= cam->unk12;

  col = gRefCollision;
  TIME(0x0803F3CC, 0x0803F3FC, 0x080997E5, IW, IW, IW, (u32)col);
  DIV_TIME((x << 8) + (x << 4), col->pxWidth - 240);
  gBgScrollRegs[3][0] = cam->unk28 = scrollX = Div((x << 8) + (x << 4), col->pxWidth - 240);

  TIME(0x0803F3FE, 0x0803F416, 0x080997E5, IW, IW, (u32)col);
  DIV_TIME((y << 6) + (y << 3), col->pxHeight - 160);
  gBgScrollRegs[3][1] = cam->unk2A = scrollY = Div((y << 6) + (y << 3), col->pxHeight - 160);

  offsets = ((u32)scrollY << 16) | (u32)scrollX;
  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)0x0400001C;
  gHBlankCopySize = 4;

  cursor = gBgOffsetsHBlankPrimary;
  DMA3_FILL32(offsets, cursor, 160 * 4);

  offsets = (((u32)scrollX - (gUnknown_03005120 >> 1)) & 0x1FF) | ((u32)scrollY << 16);
  startRow = 120 - scrollY;
  TIME(0x0803F418, 0x0803F468, 0x0803F46B, IW, IW, IW, IW, IW, IW, IW, DMA3, IW);
  BAND_TIME(0x0803F46A, startRow, cursor);
  cursor += startRow;
  for (i = 0; i < 16; i++) {
    s32 row = startRow + i;
    if (row >= 0) {
      if (row > 159) {
        break;
      }
      *cursor++ = offsets;
    }
  }

  cursor = gBgOffsetsHBlankPrimary;
  offsets = ((u32)scrollY << 16) | (((u32)scrollX + (gUnknown_03005120 >> 1)) & 0x1FF);
  startRow = 176 - scrollY;
  TIME(0x0803F482, 0x0803F4A0, 0x0803F4A3, IW, IW);
  BAND_TIME(0x0803F4A2, startRow, cursor);
  cursor += startRow;
  for (i = 0; i < 16; i++) {
    s32 row = startRow + i;
    if (row >= 0) {
      if (row > 159) {
        break;
      }
      *cursor++ = offsets;
    }
  }
  TIME(0x0803F4BA, 0x0803F4C6, BACK);
}
