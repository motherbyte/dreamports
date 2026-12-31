// The screens of menus: their pictures, and their fade in and out through a window.
#include "ui.h"
#include "time.h"
#include "core.h"

#define DISPCNT_WIN0_ON 0x2000
#define DISPCNT_WIN1_ON 0x4000
enum { WINREG_WIN0H, WINREG_WIN1H, WINREG_WIN0V, WINREG_WIN1V, WINREG_WININ, WINREG_WINOUT };

/** 0x08052878, sub_80528AC: a picture of the menus: its place kept, its tiles, and for a background its map, on the
 *  list to copy to video memory, and its colours into the palette, each as its flags ask. */
void sub_80528AC(struct Strc_80528AC *param0) {
  struct Strc0 *strc0;
  struct GraphicsData *gfx;
#ifndef MATCHING
  // whether the tiles' and the map's entries were taken, which decides where the original's runs after them start
  bool32 tilesPopped = FALSE, layoutPopped = FALSE;
#endif

  strc0 = &*(struct Strc0 *)((u8 *)TASK_DATA(gTask_03006240) + 0);
  strc0 = &strc0[param0->unk2B];

  strc0->unk4 = param0->unk0.unk4;
  strc0->unk8 = param0->unk0.unk8;
  strc0->unk9 = param0->unk0.unk9;
  strc0->unkA = param0->unk0.unkA;
  strc0->unkB = param0->unk0.unkB;

#ifndef MATCHING
  if (!(param0->unk2A & 0x8))
    TIME(0x08052878, 0x080528B6, 0x08052951, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  else if (!(param0->unk2A & 0x1))
    TIME(0x08052878, 0x080528BE, 0x080528ED, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
#endif
  if (param0->unk2A & 0x8) {
    if (param0->unk2A & 0x1) {
      TIME(0x08052878, 0x080528C2, 0x0805367D, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
      gfx = UiGfxStackPop();
      if (gfx != NULL) {
        gfx->src = param0->tiles;
        gfx->dest = param0->vramC;
        gfx->size = param0->tilesSize;
        gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex] = gfx;
        gVramGraphicsCopyQueueIndex = (gVramGraphicsCopyQueueIndex + 1) & 31;
      }
#ifndef MATCHING
      if (gfx != NULL) tilesPopped = TRUE;
      else TIME(0x080528C4, 0x080528C8, 0x080528ED);
#endif
    }
    if (param0->unk2A & 0x4) {
      DMA3_COPY16(param0->palette, &gObjPalette[param0->unk28 * 16], param0->paletteSize);
      gFlags |= 0x2;
    }
#ifndef MATCHING
    if (!(param0->unk2A & 0x4)) {
      if (tilesPopped) TIME(0x080528C4, 0x080528F8, 0x08052927, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
      else TIME(0x080528EC, 0x080528F8, 0x08052927, IW);
    }
#endif
    strc0->unk0 = ((u32)param0->vramC - 0x06010000) / 32;
#ifndef MATCHING
    if (!(param0->unk2A & 0x4)) TIME(0x08052926, 0x08052930, 0x08052A4F, IW, IW);
    else if (tilesPopped)
      TIME(0x080528C4, 0x08052930, 0x08052A4F, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, 0x040000D4u, IW,
           0x040000D8u, IW, 0x040000DCu, 0x040000DCu, IW, IW, IW, IW);
    else
      TIME(0x080528EC, 0x08052930, 0x08052A4F, IW, IW, 0x040000D4u, IW, 0x040000D8u, IW, 0x040000DCu, 0x040000DCu, IW,
           IW, IW, IW);
    TIME(0x08052A4E, 0x08052A52, BACK);
#endif
  } else {
    void *vram = (param0->uiGfxID & 0x80) ? (u8 *)VRAM + ((gBgCntRegs[param0->unk29] & 0xC) << 12) + 0
                                          : (u8 *)VRAM + ((gBgCntRegs[param0->unk29] & 0xC) << 12) + 32;
    void *layout = ((u8 *)VRAM + ((gBgCntRegs[param0->unk29] & 0x1F00) << 3));

#ifndef MATCHING
    // the two ways to the tiles' place, then on to the tiles' flag
    if (param0->uiGfxID & 0x80) {
      TIME(0x08052950, 0x08052976, 0x08052993, IW, IW, IW);
      if (param0->unk2A & 0x1) TIME(0x08052992, 0x080529BC, 0x0805367D, IW, IW, IW);
      else TIME(0x08052992, 0x080529B8, 0x080529E5, IW, IW, IW);
    } else {
      TIME(0x08052950, 0x0805295C, 0x0805297D, IW);
      if (param0->unk2A & 0x1) TIME(0x0805297C, 0x080529BC, 0x0805367D, IW, IW, IW, IW, IW);
      else TIME(0x0805297C, 0x080529B8, 0x080529E5, IW, IW, IW, IW, IW);
    }
#endif
    if (param0->unk2A & 0x1) {
      gfx = UiGfxStackPop();
      if (gfx != NULL) {
        gfx->src = param0->tiles;
        gfx->dest = vram;
        gfx->size = param0->tilesSize;
        gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex] = gfx;
        gVramGraphicsCopyQueueIndex = (gVramGraphicsCopyQueueIndex + 1) & 31;
      }
#ifndef MATCHING
      if (gfx != NULL) tilesPopped = TRUE;
      else TIME(0x080529BE, 0x080529C2, 0x080529E5);
#endif
    }
#ifndef MATCHING
    if (tilesPopped)
      TIME(0x080529BE, (param0->unk2A & 0x10) ? 0x080529F0 : 0x080529EC,
           (param0->unk2A & 0x10) ? 0x0805367D : 0x08052A19, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    else
      TIME(0x080529E4, (param0->unk2A & 0x10) ? 0x080529F0 : 0x080529EC,
           (param0->unk2A & 0x10) ? 0x0805367D : 0x08052A19, IW);
#endif
    if (param0->unk2A & 0x10) {
      gfx = UiGfxStackPop();
      if (gfx != NULL) {
        gfx->src = param0->layout;
        gfx->dest = layout;
        gfx->size = param0->layoutSize;
        gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex] = gfx;
        gVramGraphicsCopyQueueIndex = (gVramGraphicsCopyQueueIndex + 1) & 31;
      }
#ifndef MATCHING
      if (gfx != NULL) layoutPopped = TRUE;
      else TIME(0x080529F2, 0x080529F6, 0x08052A19);
#endif
    }
    if (param0->unk2A & 0x4) {
      DMA3_COPY16(param0->palette, &gBgPalette[param0->unk28 * 16], param0->paletteSize);
      gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
    }
#ifndef MATCHING
    if (!(param0->unk2A & 0x4)) {
      if (layoutPopped) TIME(0x080529F2, 0x08052A20, 0x08052A4F, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
      else TIME(0x08052A18, 0x08052A20, 0x08052A4F, IW);
      TIME(0x08052A4E, 0x08052A52, BACK);
    } else if (layoutPopped)
      TIME(0x080529F2, 0x08052A52, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, 0x040000D4u, IW, 0x040000D8u,
           IW, 0x040000DCu, 0x040000DCu, IW, IW);
    else
      TIME(0x08052A18, 0x08052A52, BACK, IW, IW, 0x040000D4u, IW, 0x040000D8u, IW, 0x040000DCu, 0x040000DCu, IW, IW);
#endif
  }
}

/** 0x08054208, sub_805423C: a screen of menus a step further in its fade, through a window over the whole screen and
 *  the blend's brightness. Waits `unk0` frames first. Gives back TRUE once the fade is done. */
u8 sub_805423C(struct StrcUi_805423C *param0) {
  u16 r2;
#ifndef MATCHING
  u16 preBldY, preUnk0;
#endif

#ifndef MATCHING
  if (param0->unk2 != 0) TIME(0x08054208, 0x0805421E, 0x0805422F, IW, IW);
  else {
    TIME(0x08054208, 0x08054212, 0x08054225, IW);
    TIME(0x08054224, 0x0805422C, 0x0805422F, IW);
  }
#endif
  if (param0->unk2 != 0) gDispCnt |= DISPCNT_WIN1_ON;
  else gDispCnt |= DISPCNT_WIN0_ON;

#ifndef MATCHING
  if (param0->unkA & 0x1) TIME(0x0805422E, 0x08054248, 0x08054297, IW, IW, IW, IW);
  else if (param0->unkA & 0x10) {
    TIME(0x0805422E, 0x0805423A, 0x08054259, IW, IW);
    TIME(0x08054258, 0x08054264, 0x0805427D);
    TIME(0x0805427C, 0x08054282, 0x08054297, IW, IW);
  } else if ((u8)param0->unkA == 0) {
    TIME(0x0805422E, 0x0805423A, 0x08054259, IW, IW);
    TIME(0x08054258, 0x0805425E, 0x08054271);
    TIME(0x08054270, 0x08054282, 0x08054297, IW, IW);
  } else if (param0->unkA & 0x8) {
    TIME(0x0805422E, 0x0805423A, 0x08054259, IW, IW);
    TIME(0x08054258, 0x0805425E, 0x08054271);
    TIME(0x08054270, 0x08054276, 0x08054289);
    TIME(0x08054288, 0x08054294, 0x08054297, IW);
  } else {
    TIME(0x0805422E, 0x0805423A, 0x08054259, IW, IW);
    TIME(0x08054258, 0x0805425E, 0x08054271);
    TIME(0x08054270, 0x08054276, 0x08054289);
    TIME(0x08054288, 0x08054290, 0x08054297);
  }
#endif
  if (param0->unkA & 0x1) {
    gBldRegs.bldCnt = 0x3F3F;
    gBldRegs.bldAlpha = 16;
  } else if (param0->unkA & 0x10) {
    gBldRegs.bldCnt = 0x203F;
    gBldRegs.bldAlpha = 0;
  } else if ((u8)param0->unkA == 0) {
    gBldRegs.bldCnt = 0xF;
    gBldRegs.bldAlpha = 0;
  } else if (param0->unkA & 0x8) {
    gBldRegs.bldCnt = 0x3F3F;
  }

#ifndef MATCHING
  if (param0->unk2 != 0) TIME(0x08054296, 0x080542B0, 0x080542CF, IW, IW, IW, IW);
  else {
    TIME(0x08054296, 0x0805429C, 0x080542C1, IW);
    TIME(0x080542C0, 0x080542CC, 0x080542CF, IW, IW, IW);
  }
#endif
  if (param0->unk2 != 0) {
    gWinRegs[WINREG_WIN1H] = 240;
    gWinRegs[WINREG_WIN1V] = 160;
    gWinRegs[WINREG_WININ] |= 0x3F00;
    gWinRegs[WINREG_WINOUT] |= 0x1F;
  } else {
    gWinRegs[WINREG_WIN0H] = 240;
    gWinRegs[WINREG_WIN0V] = 160;
    gWinRegs[WINREG_WININ] |= 0x3F;
    gWinRegs[WINREG_WINOUT] |= 0x1F;
  }

#ifndef MATCHING
  if (param0->unk4 & 0xC) TIME(0x080542CE, 0x080542EA, 0x080542F5, IW, IW, IW, IW, IW);
  else {
    TIME(0x080542CE, 0x080542E4, 0x080542F1, IW, IW, IW, IW);
    TIME(0x080542F0, 0x080542F2, 0x080542F5, IW);
  }
#endif
  if (param0->unk4 & 0xC) gBldRegs.bldCnt |= 0x80;
  else gBldRegs.bldCnt |= 0xC0;

#ifndef MATCHING
  if (param0->unk4 & 5) TIME(0x080542F4, 0x08054306, 0x08054313, IW, IW);
  else {
    TIME(0x080542F4, 0x080542FE, 0x08054309, IW);
    TIME(0x08054308, 0x08054310, 0x08054313, IW);
  }
#endif
  if (param0->unk4 & 5) gBldRegs.bldY = param0->unk6 >> 8;
  else gBldRegs.bldY = 32 - (param0->unk6 >> 8);

  r2 = param0->unk6;
#ifndef MATCHING
  preBldY = gBldRegs.bldY;
  if (preBldY >= 32) TIME(0x08054312, 0x08054320, 0x08054323, IW, IW, IW, IW);
  else TIME(0x08054312, 0x0805431C, 0x08054323, IW, IW, IW);
#endif
  if (gBldRegs.bldY >= 32) gBldRegs.bldY = 32;
  gBldRegs.bldY >>= 1;

#ifndef MATCHING
  preUnk0 = param0->unk0;
#endif
  if (param0->unk0 != 0) {
    r2 = param0->unk8;
    if (param0->unk0 >= param0->unk8) param0->unk0 -= r2;
    else param0->unk0 = 0;
#ifndef MATCHING
    TIME(0x08054322, 0x0805433A, preUnk0 >= param0->unk8 ? 0x0805433D : 0x08054341, IW, IW, IW, IW, IW, IW);
    if (preUnk0 >= param0->unk8) TIME(0x0805433C, 0x0805433E, 0x08054343);
    else TIME(0x08054340, 0x08054340, 0x08054343);
    TIME(0x08054342, 0x08054346, 0x08054369, IW);
    TIME(0x08054368, 0x0805436C, BACK);
#endif
    return FALSE;
  } else {
    param0->unk6 = r2 + param0->unk8;
#ifndef MATCHING
    TIME(0x08054322, 0x08054330, 0x08054349, IW, IW, IW, IW);
#endif
    if (param0->unk6 >= 0x2000) {
      param0->unk6 = 0x2000;
      TIME(0x08054348, 0x08054354, 0x08054361, IW, IW);
      TIME(0x08054360, 0x0805436C, BACK, IW);
      return TRUE;
    }
    TIME(0x08054348, 0x08054358, 0x08054369, IW, IW);
    TIME(0x08054368, 0x0805436C, BACK);
    return FALSE;
  }
}

/** 0x08054370, sub_80543A4: a screen of menus' window and blend as sub_805423C sets them, with no step of the fade. */
void sub_80543A4(struct StrcUi_805423C *param0) {
#ifndef MATCHING
  if (param0->unk2 != 0) TIME(0x08054370, 0x0805437A, 0x0805437D, IW);
  else TIME(0x08054370, 0x0805437A, 0x0805438D, IW);
  if (param0->unk2 != 0) TIME(0x0805437C, 0x08054386, 0x08054397, IW);
  else TIME(0x0805438C, 0x08054394, 0x08054397, IW);
#endif
  if (param0->unk2 != 0) gDispCnt |= DISPCNT_WIN1_ON;
  else gDispCnt |= DISPCNT_WIN0_ON;

  TIME(0x08054396, 0x080543A2, param0->unkA & 0x1 ? 0x080543A5 : 0x080543C1, IW, IW);
  if (param0->unkA & 0x1) {
    gBldRegs.bldCnt = 0x3F3F;
    gBldRegs.bldAlpha = 16;
    TIME(0x080543A4, 0x080543B0, 0x080543D1, IW, IW);
  } else if ((u8)param0->unkA == 0) {
    gBldRegs.bldCnt = 0xF;
    gBldRegs.bldAlpha = 0;
    TIME(0x080543C0, 0x080543C8, 0x080543CB);
    TIME(0x080543CA, 0x080543CE, 0x080543D1, IW, IW);
  }
#ifndef MATCHING
  else TIME(0x080543C0, 0x080543C8, 0x080543D1);
#endif

  TIME(0x080543D0, 0x080543D6, param0->unk2 != 0 ? 0x080543D9 : 0x080543F5, IW);
  if (param0->unk2 != 0) {
    gWinRegs[WINREG_WIN1H] = 240;
    gWinRegs[WINREG_WIN1V] = 160;
    gWinRegs[WINREG_WININ] |= 0x3F00;
    gWinRegs[WINREG_WINOUT] |= 0x1F;
    TIME(0x080543D8, 0x080543EA, 0x08054403, IW, IW, IW);
  } else {
    gWinRegs[WINREG_WIN0H] = 240;
    gWinRegs[WINREG_WIN0V] = 160;
    gWinRegs[WINREG_WININ] |= 0x3F;
    gWinRegs[WINREG_WINOUT] |= 0x1F;
    TIME(0x080543F4, 0x08054400, 0x08054403, IW, IW, IW);
  }

  TIME(0x08054402, 0x08054418, param0->unk4 & 0xC ? 0x0805441B : 0x08054425, IW, IW, IW, IW);
#ifndef MATCHING
  if (param0->unk4 & 0xC) TIME(0x0805441A, 0x0805441E, 0x08054429, IW);
  else TIME(0x08054424, 0x08054426, 0x08054429, IW);
#endif
  if (param0->unk4 & 0xC) gBldRegs.bldCnt |= 0x80;
  else gBldRegs.bldCnt |= 0xC0;

  TIME(0x08054428, 0x08054432, param0->unk4 & 5 ? 0x08054435 : 0x0805443D, IW);
#ifndef MATCHING
  if (param0->unk4 & 5) TIME(0x08054434, 0x0805443A, 0x08054447, IW);
  else TIME(0x0805443C, 0x08054444, 0x08054447, IW);
#endif
  if (param0->unk4 & 5) gBldRegs.bldY = param0->unk6 >> 8;
  else gBldRegs.bldY = 32 - (param0->unk6 >> 8);

  TIME(0x08054446, 0x0805444E, gBldRegs.bldY >= 32 ? 0x08054451 : 0x08054455, IW, IW);
#ifndef MATCHING
  if (gBldRegs.bldY >= 32) TIME(0x08054450, 0x08054452, 0x08054455, IW);
#endif
  if (gBldRegs.bldY >= 32) gBldRegs.bldY = 32;
  gBldRegs.bldY >>= 1;
  TIME(0x08054454, 0x0805445E, BACK, IW, IW);
}
