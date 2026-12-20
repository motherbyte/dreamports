// Cosmic Angel Zone's background: scrolls background 3 proportionally to the camera and shifts two 16-line bands
// horizontally by half the stage timer using HBlank DMA.
#include "cosmic_angel_bg.h"
#include "core.h"
#include "stage_init.h"

s32 Div(s32 num, s32 denom);

/** StageBgUpdate_Zone6, 0x0803F3CC: sets background 3 scroll from the camera's position in the stage and fills the
 *  HBlank offset table with two counter-scrolling 16-line bands at rows 120 and 176 minus the vertical scroll. */
void StageBgUpdate_Zone6(s32 x, s32 y) {
  struct StageCamera *cam = &gStageCamera;
  const struct Collision *col;
  s32 scrollX, scrollY;
  u32 baseVal, bandVal;
  u32 *cursor;
  s32 startRow, i;

  x -= cam->unk10;
  y -= cam->unk12;

  col = gRefCollision;
  scrollX = Div((x << 8) + (x << 4), col->pxWidth - 240);
  gBgScrollRegs[3][0] = cam->unk28 = scrollX;

  scrollY = Div((y << 6) + (y << 3), col->pxHeight - 160);
  gBgScrollRegs[3][1] = cam->unk2A = scrollY;

  baseVal = ((u32)scrollY << 16) | (u32)scrollX;
  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)0x0400001C;
  gHBlankCopySize = 4;

  cursor = gBgOffsetsHBlankPrimary;
  DMA3_FILL32(baseVal, cursor, 160 * 4);

  bandVal = (((u32)scrollX - (gUnknown_03005120 >> 1)) & 0x1FF) | ((u32)scrollY << 16);
  startRow = 120 - scrollY;
  cursor += startRow;
  for (i = 0; i < 16; i++) {
    s32 row = startRow + i;
    if (row >= 0) {
      if (row > 159) {
        break;
      }
#ifdef MATCHING
      *cursor++ = bandVal;
#else
      *(u32 *)((uintptr_t)cursor & ~3u) = bandVal;
      cursor++;
#endif
    }
  }

  cursor = gBgOffsetsHBlankPrimary;
  bandVal = ((u32)scrollY << 16) | (((u32)scrollX + (gUnknown_03005120 >> 1)) & 0x1FF);
  startRow = 176 - scrollY;
  cursor += startRow;
  for (i = 0; i < 16; i++) {
    s32 row = startRow + i;
    if (row >= 0) {
      if (row > 159) {
        break;
      }
#ifdef MATCHING
      *cursor++ = bandVal;
#else
      *(u32 *)((uintptr_t)cursor & ~3u) = bandVal;
      cursor++;
#endif
    }
  }
}
