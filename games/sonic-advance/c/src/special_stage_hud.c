// The special stage's rings counter HUD: drops the panel, collected rings, and target rings in from the top of the
// screen and blinks either count when it is zero.
#include "special_stage_hud.h"
#include "core.h"
#include "task.h"
#include "ui.h"
#include "ui_draw.h"

struct SpHudUiGraphic {
  /* 0x00 */ const u8 *tiles;
  /* 0x04 */ const u16 *palette;
  /* 0x08 */ s32 unk8;
  /* 0x0C */ u32 unkC;
  /* 0x10 */ u32 unk10;
  /* 0x14 */ u32 unk14;
  /* 0x18 */ u32 unk18;
};

struct SpecialStageHud {
  /* 0x00 */ u8 rings[3];
  /* 0x03 */ u8 filler3[0x0D];
  /* 0x10 */ u8 target[3];
  /* 0x13 */ u8 filler13[0x2D];
  /* 0x40 */ u16 unk40;
  /* 0x42 */ u8 filler42[2];
  /* 0x44 */ u16 ringCount;
  /* 0x46 */ u8 filler46[2];
  /* 0x48 */ u16 noRingsBlink;
  /* 0x4A */ u8 filler4A[2];
  /* 0x4C */ s16 frame;
  /* 0x4E */ u8 filler4E[2];
};

extern struct SpHudUiGraphic gUiGraphics[];
extern const u8 gUnknown_08658070[];
extern const u8 gUnknown_08658074[];
extern u16 gUnknown_03005078;
extern u16 gUnknown_03005154;

void UiDrawTextFade(const u8 *text, struct GameOverB *box);

/** Task_SpecialStageHud, 0x08053CE4: slides the special stage HUD panel, collected rings count, and target rings count
 *  into view and draws their digits each frame, blinking zero counts. */
void Task_SpecialStageHud(void) {
  struct GameOverB box;
  u8 blink = ((struct SpecialStageHud *)TASK_DATA(gCurTask))->noRingsBlink;
  s16 frame = ++((struct SpecialStageHud *)TASK_DATA(gCurTask))->frame;
  s16 baseX;
  s16 targetX;
  u8 *digits;

  baseX = 90;
  targetX = 114;

  if ((u16)(frame - 10) < 20) {
    box.unkC = (((u32)((frame - 10) << 6) / 20u) - 70);
  } else if (frame >= 30) {
    box.unkC = -6;
  } else {
    box.unkC = -70;
  }

  box.qUnkA = baseX + 4;
  box.unkE = 1;
  box.unk8 = 24;
  box.unk10 = 3;
  box.unk12 = 10;
  box.unk16 = 1;
  UiDrawTextFade(gUnknown_08658074, &box);

  digits = ((struct SpecialStageHud *)TASK_DATA(gCurTask))->rings;
  if (gUnknown_03005078 > 999) {
    digits[0] = 41;
    digits[1] = 41;
    digits[2] = 41;
  } else {
    u32 val = gUnknown_03005078;
    s32 i;
    for (i = 0; i < 3; i++) {
      u32 q = val / 10u;
      digits[2 - i] = (val - q * 10u) + 32;
      val = q;
    }
  }
  ((struct SpecialStageHud *)TASK_DATA(gCurTask))->ringCount = gUnknown_03005078;

  if ((u16)(frame - 20) < 20) {
    box.unkC = (((u32)((frame - 20) << 6) / 20u) - 64);
  } else if (frame >= 40) {
    box.unkC = 0;
  } else {
    box.unkC = -64;
  }

  box.unk12 = 6;
  box.unk8 = 16;
  box.unk10 = 0;
  box.unk16 = 1;

  if (gUnknown_03005078 <= 9) {
    box.qUnkA = baseX + 12;
    box.unkE = 1;
    if (gUnknown_03005078 == 0) {
      u8 cur = blink;
      blink = (u8)(cur + 1);
      UiDrawTextFade(&gUnknown_08658070[cur >> 3], &box);
      blink &= 31;
      ((struct SpecialStageHud *)TASK_DATA(gCurTask))->noRingsBlink = blink;
    } else {
      UiDrawTextFade(&digits[2], &box);
    }
  } else if (gUnknown_03005078 <= 99) {
    box.qUnkA = baseX + 8;
    box.unkE = 2;
    UiDrawTextFade(&digits[1], &box);
  } else {
    box.qUnkA = baseX + 4;
    box.unkE = 3;
    UiDrawTextFade(digits, &box);
  }

  digits = ((struct SpecialStageHud *)TASK_DATA(gCurTask))->target;
  if (gUnknown_03005154 > 999) {
    digits[0] = 41;
    digits[1] = 41;
    digits[2] = 41;
  } else {
    u32 val = gUnknown_03005154;
    s32 i;
    for (i = 0; i < 3; i++) {
      u32 q = val / 10u;
      digits[2 - i] = (val - q * 10u) + 32;
      val = q;
    }
  }
  ((struct SpecialStageHud *)TASK_DATA(gCurTask))->ringCount = gUnknown_03005154;

  if ((u16)(frame - 15) < 20) {
    box.unkC = (((u32)((frame - 15) << 6) / 20u) - 52);
  } else if (frame >= 35) {
    box.unkC = 12;
  } else {
    box.unkC = -52;
  }

  box.unk12 = 6;
  box.unk8 = 16;
  box.unk10 = 0;
  box.unk16 = 1;

  if (gUnknown_03005154 <= 9) {
    box.qUnkA = targetX + 12;
    box.unkE = 1;
    if (gUnknown_03005154 == 0) {
      u8 cur = blink;
      blink = (u8)(cur + 1);
      UiDrawTextFade(&gUnknown_08658070[(u8)(cur >> 3)], &box);
      blink &= 31;
      ((struct SpecialStageHud *)TASK_DATA(gCurTask))->noRingsBlink = blink;
    } else {
      UiDrawTextFade(&digits[2], &box);
    }
  } else if (gUnknown_03005154 <= 99) {
    box.qUnkA = targetX + 8;
    box.unkE = 2;
    UiDrawTextFade(&digits[1], &box);
  } else {
    box.qUnkA = targetX + 4;
    box.unkE = 3;
    UiDrawTextFade(digits, &box);
  }
}

/** SpecialStageHudLoadGfx, 0x08054034: loads the red zero tiles, digit tiles, and HUD panel into OBJ VRAM. */
void SpecialStageHudLoadGfx(void) {
  struct Strc_80528AC gfx;

  gfx.uiGfxID = 0;
  gfx.unk2B = 0;
  gfx.tiles = gUiGraphics[0].tiles + (124 * 32);
  gfx.palette = gUiGraphics[0].palette;
  gfx.vramC = (u8 *)(OBJ_VRAM0 + 0x78A0);
  gfx.tilesSize = 6 * 32;
  gfx.paletteSize = 32;
  gfx.unk28 = 6;
  gfx.unk2A = 9;
  gfx.unk0.unk4 = gUiGraphics[0].unk8;
  gfx.unk0.unk8 = gUiGraphics[0].unkC;
  gfx.unk0.unk9 = gUiGraphics[0].unk10;
  gfx.unk0.unkA = gUiGraphics[0].unk14;
  gfx.unk0.unkB = gUiGraphics[0].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 0;
  gfx.unk2B = 0;
  gfx.tiles = gUiGraphics[0].tiles + (32 * 32);
  gfx.palette = gUiGraphics[0].palette;
  gfx.vramC = (u8 *)(OBJ_VRAM0 + 0x75E0);
  gfx.tilesSize = 22 * 32;
  gfx.paletteSize = 32;
  gfx.unk28 = 6;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[0].unk8;
  gfx.unk0.unk8 = gUiGraphics[0].unkC;
  gfx.unk0.unk9 = gUiGraphics[0].unk10;
  gfx.unk0.unkA = gUiGraphics[0].unk14;
  gfx.unk0.unkB = gUiGraphics[0].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 46;
  gfx.unk2B = 3;
  gfx.tiles = gUiGraphics[46].tiles;
  gfx.palette = gUiGraphics[46].palette;
  gfx.tilesSize = 32 * 32;
  gfx.paletteSize = 32;
  gfx.unk28 = 10;
  gfx.vramC = (u8 *)(OBJ_VRAM0 + 0x7BE0);
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[46].unk8;
  gfx.unk0.unk8 = gUiGraphics[46].unkC;
  gfx.unk0.unk9 = gUiGraphics[46].unk10;
  gfx.unk0.unkA = gUiGraphics[46].unk14;
  gfx.unk0.unkB = gUiGraphics[46].unk18;
  sub_80528AC(&gfx);
}

/** CreateSpecialStageHud, 0x080541BC: creates the special stage HUD task, resets its UI graphics stack, and loads its
 *  tiles. */
void CreateSpecialStageHud(void) {
  struct Task *t = TaskCreate(CODE(Task_SpecialStageHud), sizeof(struct SpecialStageHud), 0x1180, 0, NULL);
  ((struct SpecialStageHud *)TASK_DATA(t))->unk40 = 0;
  ((struct SpecialStageHud *)TASK_DATA(t))->frame = 0;
#ifndef MATCHING
  // with the bugs fixed the blink of the rings' zero starts from its first frame, where the cartridge never sets it
  // (special/hud.js)
  extern int sa_fixes_on(void);
  if (sa_fixes_on()) ((struct SpecialStageHud *)TASK_DATA(t))->noRingsBlink = 0;
#endif
  UiGfxStackInit();
  SpecialStageHudLoadGfx();
}
