// Ice Mountain's background: its mountains on background 3, moved a little as the camera crosses the stage and
// down it, and the falling snow on background 0 over everything, drifting right with the camera and the stage's
// clock and falling a pixel a frame, added to what is under it. The snow is only shown while the stage has water.
#include "core.h"
#include "stage_init.h"
#include "screen.h"
#include "background.h"
#include "time.h"
#include "ice_mountain_bg.h"

s32 Div(s32 num, s32 denom);
void UpdateBgAnimationTiles(struct Background *bg);

// the backgrounds' templates in the cartridge, the fourth of them the snow's
extern const struct Background gUnknown_084A6A60[];

// how far the background moves across the stage, in pixels, and down it worked out below as 256, 64 and 32
#define BG_SCROLL_X 16
// the blend the snow is added with: its own colours at full, and what is under it at full
#define BLD_ALPHA_SNOW 0x1010
// background 0's control register: priority 0, its tiles at 0xC000 in video memory, 256 by 256
#define BG0CNT_SNOW 0x1B0C
// where the snow's tiles and map go in video memory
#define SNOW_TILES_VRAM (VRAM + 0xC000)
#define SNOW_MAP_VRAM (VRAM + 0xD800)
// the snow's tile map, and how many of its tiles it shows across and down
#define TILEMAP_SNOW 71
#define SNOW_TILES 32

/** StageBgUpdate_Zone4Acts12, 0x0803ED50: Ice Mountain's background, background 3, moved across by up to 16
 *  pixels as the camera crosses the stage, and down by up to 352 lines as it goes down it; and the falling snow,
 *  background 0, over it: across by the camera's place and a quarter of it more, and the stage clock's quarter,
 *  and down by the camera's place and 256 more, less the clock, a pixel a frame. While the stage has no water
 *  the snow is off its display control too. */
void StageBgUpdate_Zone4Acts12(s32 x, s32 y) {
  struct StageCamera *cam = &gStageCamera;
  u16 *scrollRegs;
  struct Background *bg;
  const struct Collision *collision;
  s32 time;
  s32 snowX;

  gBldRegs.bldCnt = 0x3F41;
  gBldRegs.bldAlpha = BLD_ALPHA_SNOW;

  x -= cam->unk10;
  y -= cam->unk12;

  bg = &gStageBackgrounds[0];
  scrollRegs = gBgScrollRegs[0];
  snowX = x + (x >> 2);
  time = gUnknown_03005120;
  scrollRegs[0] = (snowX + ((u32)time >> 2)) & 0xFF;
  scrollRegs[1] = (y + 256 - time) & 0xFF;

  TIME(0x0803ED50, 0x0803EDA2, 0x080019C1u, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(bg);
  TIME(0x0803EDA4, 0x0803EDA8, 0x080025B1u);
  UpdateBgAnimationTiles(bg);

  collision = gRefCollision;
  TIME(0x0803EDAA, 0x0803EDBA, 0x080997E5u, IW, (u32)collision + 28u);
#ifndef MATCHING
  if (gba_clock_swi(0x080997E4, 6, (u32)(x << 4), (u32)(collision->pxWidth - 240), 0, NULL) == 0)
    TIME(0x080997E6, 0x080997E6, BACK);
#endif
  scrollRegs[6] = cam->unk28 = Div(x << 4, collision->pxWidth - 240);
  TIME(0x0803EDBC, 0x0803EDD4, 0x080997E5u, IW, IW, (u32)collision + 30u);
#ifndef MATCHING
  if (gba_clock_swi(0x080997E4, 6, (u32)((y << 8) + (y << 6) + (y << 5)), (u32)(collision->pxHeight - DISPLAY_HEIGHT), 0, NULL) == 0)
    TIME(0x080997E6, 0x080997E6, BACK);
#endif
  scrollRegs[7] = cam->unk2A = Div((y << 8) + (y << 6) + (y << 5), collision->pxHeight - DISPLAY_HEIGHT);

  if ((u8)gStageWater.unk0 == 0) {
    gDispCnt &= 0xFEFF;
    TIME(0x0803EDD6, 0x0803EDEE, 0x0803EE25u, IW, IW, IW, IW);
  } else {
    gDispCnt |= DISPCNT_BG0_ON;
    TIME(0x0803EDD6, 0x0803EDE2, 0x0803EE1Du, IW, IW, IW);
    TIME(0x0803EE1C, 0x0803EE22, 0x0803EE25u, IW, IW);
  }
  if ((u8)gStageWater.unk0 == 0) {
    REG_WRITE16(REG_DISPCNT, REG_READ16(REG_DISPCNT) & 0xFEFF);
    TIME(0x0803EE24, 0x0803EE36, 0x0803EE39u, IW, IW, 0x04000000u, 0x04000000u);
  } else {
    TIME(0x0803EE24, 0x0803EE2A, 0x0803EE39u, IW, IW);
  }
  TIME(0x0803EE38, 0x0803EE42, BACK);
}

/** CreateStageBg_Zone4, 0x0803F6E0: the falling snow's background made anew: background 0's control register and
 *  blend set, its tile map copied from the template, its tiles at 0xC000 and its map at 0xD800 in video memory,
 *  32 of its tiles across and down, and drawn. */
void CreateStageBg_Zone4(void) {
  struct Background *bg = &gStageBackgrounds[0];

  gBldRegs.bldAlpha = BLD_ALPHA_SNOW;
  gBgCntRegs[0] = BG0CNT_SNOW;

  *bg = gUnknown_084A6A60[3];

  bg->tilemapId = TILEMAP_SNOW;
  bg->graphics.dest = (void *)SNOW_TILES_VRAM;
  bg->layoutVram = (u16 *)SNOW_MAP_VRAM;
  bg->targetTilesX = SNOW_TILES;
  bg->targetTilesY = SNOW_TILES;

  DrawBackground(bg);
}
