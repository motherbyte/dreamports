// The Moon Zone's scrolling space background: background 1 drawn at origin and scrolled per scanline from line 90 down
// across five bands that speed up toward the bottom of the screen, driven by HBlank and reset on VBlank.
#include "core.h"
#include "stage_init.h"
#include "screen.h"
#include "background.h"
#include "moon_zone_bg.h"
#include "time.h"

#define REG_BG1HOFS 0x014

/** StageBgUpdate_Zone7Act2, 0x0803F4F8: draws background 1 at zero scroll, fills the HBlank offset buffer from line
 *  90 down with four DMA-filled bands and a 31-line accelerating bottom strip, and queues the HBlank and VBlank
 *  scroll callbacks for the frame. */
void StageBgUpdate_Zone7Act2(s32 x, s32 y) {
  struct StageCamera *cam = &gStageCamera;
  struct Background *bg = &gStageBackgrounds[3];
  s16 *scrollRegs = gBgScrollRegs[0];
  u32 *cursor;
  u32 stageTime;
  s32 i;

  cam->unk28 = 0;
  scrollRegs[2] = 0;
  cam->unk2A = 0;
  scrollRegs[3] = 0;

  bg->scrollX = 0;
  bg->scrollY = 0;
  TIME(0x0803F4F8, 0x0803F512, 0x080019C1, IW, IW, IW, IW, IW, IW);
  DrawBackground(bg);

  cursor = (u32 *)gBgOffsetsHBlankPrimary;
  cursor += 90;
  stageTime = gUnknown_03005120;

  DMA3_FILL32((stageTime >> 6) & 0xFF, cursor, 40);
  cursor += 10;

  DMA3_FILL32((stageTime >> 5) & 0xFF, cursor, 20);
  cursor += 5;

  DMA3_FILL32((stageTime >> 4) & 0xFF, cursor, 32);
  cursor += 8;

  DMA3_FILL32((stageTime >> 3) & 0xFF, cursor, 64);
  cursor += 16;
  TIME(0x0803F514, 0x0803F576, 0x0803F579, IW, IW, DMA3, DMA3, DMA3, DMA3);

  for (i = 1; i <= 31; i++) {
    *cursor++ = ((gUnknown_03005120 >> 3) + ((gUnknown_03005120 * i) >> 5)) & 0xFF;
    TIME(0x0803F578, 0x0803F58A, i < 31 ? 0x0803F579 : 0x0803F58D, IW, gUnknown_03005120, IW);
  }

  gHBlankCallbacks[gNumHBlankCallbacks++] = CODE(HBlankCallback_803F8F8);
  gFlags |= FLAGS_EXECUTE_HBLANK_CALLBACKS;

  gVBlankCallbacks[gNumVBlankCallbacks++] = CODE(VBlankCallback_803F8EC);
  gFlags |= FLAGS_EXECUTE_VBLANK_CALLBACKS;
  TIME(0x0803F58C, 0x0803F5C8, BACK, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** VBlankCallback_803F8EC, 0x0803F8EC to 0x0803F8F2: clears BG1 horizontal and vertical scroll at VBlank. */
void VBlankCallback_803F8EC(void) {
  REG_WRITE32(REG_BG1HOFS, 0);
  TIME(0x0803F8EC, 0x0803F8F2, BACK, 0x04000014);
}

/** HBlankCallback_803F8F8, 0x0803F8F8: writes BG1's per-line scroll offset from scanline 90 to 158, and zero on all
 *  other scanlines. */
void HBlankCallback_803F8F8(u8 vcount) {
  s32 row = vcount - 90;

  if (row >= 0 && vcount != 159) {
    u32 *offsets = (u32 *)((u8 *)gBgOffsetsHBlankSecondary + 360);
    REG_WRITE32(REG_BG1HOFS, offsets[row]);
    TIME(0x0803F8F8, 0x0803F91C, 0x0803F92F, IW, (u32)&offsets[row], 0x04000014);
    TIME(0x0803F92E, 0x0803F92E, BACK);
  } else {
    REG_WRITE32(REG_BG1HOFS, 0);
    TIME(0x0803F8F8, row < 0 ? 0x0803F902 : 0x0803F906, 0x0803F929);
    TIME(0x0803F928, 0x0803F92E, BACK, 0x04000014);
  }
}
