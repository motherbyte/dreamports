// Angel Island's clouds over the stage: background 0, added to what is under it at three quarters of its own
// colours, drifting left a pixel every four frames with the stage's clock, wherever the camera is.
// Sources: SAT-R/sa1 at fdd8956, src/game/stage/backgrounds/zone_5.c.
#include "core.h"
#include "stage_init.h"
#include "screen.h"
#include "background.h"
#include "time.h"
#include "angel_island_bg.h"

void UpdateBgAnimationTiles(struct Background *bg);

// the backgrounds' templates in the cartridge, the fourth of them the clouds'
extern const struct Background gUnknown_084A6A60[];

// background 0's control register: priority 3, its tiles at 0xC000 in video memory, 256 by 256
#define BG0CNT_CLOUDS 0x1C0F
// the clouds' tile map
#define TILEMAP_CLOUDS 72

// the blend: background 0 over every layer, added, and how much of each: 12 of 16 of its own colours, and what is
// under it at full
#define BLD_CNT_LAYER 0x3F41
#define BLD_ALPHA_LAYER 0x100C
// the layer is 256 pixels across, and moves one pixel in this many frames
#define LAYER_WIDTH 256
#define LAYER_SLOWNESS 4

/** StageBgUpdate_Zone5Acts12, 0x0803F88C: Angel Island's layer, background 0, shown and added to what is under
 *  it, moved left by a quarter of the stage's clock, round and round its 256 pixels, and not down at all, then
 *  drawn with its moving tiles a frame further. */
void StageBgUpdate_Zone5Acts12(s32 x, s32 y) {
  struct Background *bg;

  gDispCnt |= DISPCNT_BG0_ON;
  gBldRegs.bldCnt = BLD_CNT_LAYER;
  gBldRegs.bldAlpha = BLD_ALPHA_LAYER;

  bg = &gStageBackgrounds[0];
  gBgScrollRegs[0][0] = (LAYER_WIDTH - (gUnknown_03005120 / LAYER_SLOWNESS)) & 0xFF;
  gBgScrollRegs[0][1] = 0;
  TIME(0x0803F88C, 0x0803F8C0, 0x080019C1, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(bg);
  TIME(0x0803F8C2, 0x0803F8C6, 0x080025B1);
  UpdateBgAnimationTiles(bg);
  TIME(0x0803F8C8, 0x0803F8CC, BACK);
}

/** CreateStageBg_Zone5, 0x0803F73C: the clouds' background made anew: background 0's control register set, its
 *  tile map copied from the template, with the clouds' own, and drawn. */
void CreateStageBg_Zone5(void) {
  struct Background *bg = &gStageBackgrounds[0];

  gBgCntRegs[0] = BG0CNT_CLOUDS;

  *bg = gUnknown_084A6A60[3];
#ifndef MATCHING
  // (for the console's time: the copy is memcpy's, at 0x0809B2C4: 64 bytes on whole words from the cartridge to the
  // fast work memory, four rounds of four words, and no byte left over)
  TIME(0x0803F73C, 0x0803F750, 0x0809B2C5u, IW);
  TIME(0x0809B2C4, 0x0809B2F2, 0x0809B2DFu, ROM, IW, ROM, IW, ROM, IW, ROM, IW);
  TIME(0x0809B2DE, 0x0809B2F2, 0x0809B2DFu, ROM, IW, ROM, IW, ROM, IW, ROM, IW);
  TIME(0x0809B2DE, 0x0809B2F2, 0x0809B2DFu, ROM, IW, ROM, IW, ROM, IW, ROM, IW);
  TIME(0x0809B2DE, 0x0809B2F6, 0x0809B303u, ROM, IW, ROM, IW, ROM, IW, ROM, IW);
  TIME(0x0809B302, 0x0809B30C, 0x0809B31Fu);
  TIME(0x0809B31E, 0x0809B320, BACK);
#endif
  bg->tilemapId = TILEMAP_CLOUDS;

  TIME(0x0803F752, 0x0803F75A, 0x080019C1u, IW);
  DrawBackground(bg);
  TIME(0x0803F75C, 0x0803F760, BACK);
}
