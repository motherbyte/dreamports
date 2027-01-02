// The special stage results screen: awards rings/emerald score and continues, animates the results rows and seven
// emeralds, counts points into the total, and returns to the act.
#include "special_stage_results.h"
#include "core.h"
#include "save.h"
#include "special_stage.h"
#include "stage.h"
#include "stage_init.h"
#include "ui.h"
#include "ui_draw.h"

struct SpResultsUiGraphic {
  /* 0x00 */ const u8 *tiles;
  /* 0x04 */ const u16 *palette;
  /* 0x08 */ s32 unk8;
  /* 0x0C */ u32 unkC;
  /* 0x10 */ u32 unk10;
  /* 0x14 */ u32 unk14;
  /* 0x18 */ u32 unk18;
};

struct SpResultsMain {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Task *continuesTask;
  /* 0x10 */ struct Task *bonusTask;
  /* 0x14 */ struct Task *ringsTask;
  /* 0x18 */ struct Task *stripeTask;
  /* 0x1C */ struct Task *bandTask;
  /* 0x20 */ struct Task *emeraldsTask;
  /* 0x24 */ struct Task *totalTask;
  /* 0x28 */ s16 frame;
  /* 0x2A */ u16 countFrames;
};

struct SpResultsPiece {
  /* 0x00 */ struct GameOverB box;
  /* 0x18 */ u32 bonus;
  /* 0x1C */ u32 total;
  /* 0x20 */ u16 frame;
  /* 0x22 */ u16 countFrames;
  /* 0x24 */ u16 scroll;
  /* 0x26 */ u16 rings;
  /* 0x28 */ u8 won;
  /* 0x29 */ u8 emeralds;
  /* 0x2A */ u8 continues;
  /* 0x2B */ u8 digits[7];
};

extern struct SpResultsUiGraphic gUiGraphics[];
extern const s16 gSineTable[];
extern u16 gUnknown_03005058;
extern u16 gUnknown_03005064;
extern const char gUnknown_08681554[];
extern const char gUnknown_08681560[31];
extern const char gUnknown_08681580[];
extern const char gUnknown_08681584[];
extern const char gUnknown_08681588[];
extern const char gUnknown_0868158C[];
extern const char gUnknown_08681590[];
extern const char gUnknown_08681594[];
extern const char gUnknown_08681598[];

void *memcpy(void *dest, const void *src, unsigned long n);
void SpStageResultsDrawContinuesNumber(void);
void SpStageResultsDrawBonusNumber(void);
s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);

/** SpStageResultsFormatDigits, 0x0805C8CC: formats one of the results counters into seven ASCII-like UI glyph bytes. */
void SpStageResultsFormatDigits(u8 which) {
  struct SpResultsPiece *p = TASK_DATA(gCurTask);
  u32 val;
  s16 i;

  if (which == 0) {
    val = p->rings * 100;
  } else if (which == 1) {
    val = p->bonus;
  } else if (which == 2) {
    val = p->total;
  } else if (which == 3) {
    val = p->continues;
  }

  {
    u8 *digits;
    i = 6;
    digits = p->digits;
    for (; i >= 0; i--) {
      u32 q = Div(val, 10);
      u8 *slot = &digits[i];
      u32 tenQ = (q << 3) + (q << 1);
      u32 r = val - tenQ;
      *slot = r + 0x20;
      if (val != tenQ && which == 3) {
        *slot += 11;
      }
      val = q;
    }
  }
}

#define LOAD_RES_GFX(gfx, id, slot, vramOff, size, palSize, palRow, flags, tileOff) \
  do {                                                                              \
    (gfx).uiGfxID = (id);                                                           \
    (gfx).unk2B = (slot);                                                           \
    (gfx).tiles = gUiGraphics[(gfx).uiGfxID].tiles + (tileOff);                     \
    (gfx).palette = gUiGraphics[(gfx).uiGfxID].palette;                             \
    (gfx).tilesSize = (size);                                                       \
    (gfx).paletteSize = (palSize);                                                  \
    (gfx).unk28 = (palRow);                                                         \
    (gfx).vramC = (u8 *)(OBJ_VRAM0 + (vramOff));                                    \
    (gfx).unk2A = (flags);                                                          \
    (gfx).unk0.unk4 = gUiGraphics[(gfx).uiGfxID].unk8;                              \
    (gfx).unk0.unk8 = gUiGraphics[(gfx).uiGfxID].unkC;                              \
    (gfx).unk0.unk9 = gUiGraphics[(gfx).uiGfxID].unk10;                             \
    (gfx).unk0.unkA = gUiGraphics[(gfx).uiGfxID].unk14;                             \
    (gfx).unk0.unkB = gUiGraphics[(gfx).uiGfxID].unk18;                             \
    sub_80528AC(&(gfx));                                                            \
  } while (0)

/** SpStageResultsLoadGfx, 0x0805C960: uploads the results band, win/lose stripe, labels, emeralds, palettes, and digit
 *  font into sprite VRAM. */
void SpStageResultsLoadGfx(u8 won) {
  struct Strc_80528AC gfx;

  gfx.uiGfxID = 16;
  gfx.unk2B = 8;
  gfx.tiles = gUiGraphics[16].tiles;
  gfx.palette = gUiGraphics[16].palette;
  gfx.tilesSize = 0x200;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 14;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x77A0;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[16].unk8;
  gfx.unk0.unk8 = gUiGraphics[16].unkC;
  gfx.unk0.unk9 = gUiGraphics[16].unk10;
  gfx.unk0.unkA = gUiGraphics[16].unk14;
  gfx.unk0.unkB = gUiGraphics[16].unk18;
  sub_80528AC(&gfx);

  if (won != 0) {
    gfx.uiGfxID = 51;
    gfx.unk2B = 2;
    gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
    gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
    gfx.tilesSize = 0xE00;
    gfx.paletteSize = 0x20;
    gfx.unk28 = 0xF;
    gfx.vramC = (u8 *)OBJ_VRAM0 + 0x69A0;
    gfx.unk2A = 13;
    gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
    gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
    gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
    gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
    gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
    sub_80528AC(&gfx);

    gfx.uiGfxID = 11 + gSelectedCharacter;
    gfx.unk2B = 2;
    gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
    gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
    gfx.tilesSize = 0x600;
    gfx.paletteSize = 0xC;
    gfx.unk28 = 15;
    gfx.vramC = (u8 *)OBJ_VRAM0 + 0x63a0;
    gfx.unk2A = 13;
    gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
    gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
    gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
    gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
    gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
    sub_80528AC(&gfx);
  } else {
    gfx.uiGfxID = 53;
    gfx.unk2B = 2;
    gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
    gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
    gfx.tilesSize = 0x1400;
    gfx.paletteSize = 0x20;
    gfx.unk28 = 0xF;
    gfx.vramC = (u8 *)OBJ_VRAM0 + 0x63A0;
    gfx.unk2A = 0xD;
    gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
    gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
    gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
    gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
    gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
    sub_80528AC(&gfx);
  }

  gfx.uiGfxID = 52;
  gfx.unk2B = 3;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x1100;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0xE;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x52A0;
  gfx.unk2A = 0xD;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 54;
  gfx.unk2B = 4;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x600;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0xD;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x4CA0;
  gfx.unk2A = 0xD;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 56;
  gfx.unk2B = 5;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x20;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0xC;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x4CA0;
  gfx.unk2A = 0xC;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 57;
  gfx.unk2B = 5;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x20;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0xB;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x4CA0;
  gfx.unk2A = 0xC;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 58;
  gfx.unk2B = 5;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x20;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 10;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x4CA0;
  gfx.unk2A = 0xC;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 0;
  gfx.unk2B = 6;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 0x400;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x4A20;
  gfx.tilesSize = 0x280;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0x9;
  gfx.unk2A = 0xD;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);
}

/** CreateSpecialStageResults, 0x0805D014: awards emerald/score/continues, clears the background maps, spawns all seven
 *  results row tasks and controller, and loads the results graphics. */
void CreateSpecialStageResults(u8 showWin) {
  u8 won;
  u8 had;
  u8 emeralds;
  u8 continues;
  u16 rings;
  u16 countFrames;
  u32 bonus;
  u32 prevScore;
  struct Task *bandTask;
  struct Task *stripeTask;
  struct Task *continuesTask;
  struct Task *totalTask;
  struct Task *bonusTask;
  struct Task *ringsTask;
  struct Task *emeraldsTask;
  struct Task *mainTask;
  struct SpResultsPiece *p;
  struct UiTurnedText *tt;
  struct SpResultsMain *m;

  sub_80535FC();

  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  gBgScrollRegs[2][0] = 0;
  gBgScrollRegs[2][1] = 0;
  gBgScrollRegs[3][0] = 0;
  gBgScrollRegs[3][1] = 0;

  if (gUnknown_03005078 >= gUnknown_03005154) {
    m4aSongNumStart(47);
    won = 1;
    bonus = 10000;
    if ((gLoadedSaveGame.btnConfig >> gUnknown_08480034[gCurrentLevel]) & 1) {
      had = 1;
    } else {
      gLoadedSaveGame.btnConfig |= 1 << gUnknown_08480034[gCurrentLevel];
      had = 0;
    }
#ifndef MATCHING
    {
      extern void sa_ach_emerald_won(u8 emeralds);
      sa_ach_emerald_won(gLoadedSaveGame.btnConfig);
    }
#endif
  } else {
    m4aSongNumStart(46);
    had = 0;
    won = 0;
    bonus = 0;
  }

  emeralds = gLoadedSaveGame.btnConfig;
  rings = gUnknown_03005078;
  continues = (u8)gUnknown_0300507C + had;
  gUnknown_03005018 += continues;

  prevScore = gUnknown_03005030;
  gUnknown_03005030 = prevScore + (bonus + rings * 100);
  if (Div(gUnknown_03005030, 50000) != Div(prevScore, 50000) && gGameMode == 0) {
#ifndef MATCHING
    // with the bugs fixed the lives stop at 255, where the cartridge's go round to 0 (fixes.js lifeMore)
    extern int sa_fixes_life_more(int lives);
    gUnknown_03005024 = sa_fixes_life_more(gUnknown_03005024);
#else
    gUnknown_03005024++;
#endif
  }

  if (bonus > (u32)(rings * 100)) {
    countFrames = Div(bonus, 100);
  } else {
    countFrames = rings;
  }

  UiGfxStackInit();

  bandTask = TaskCreate(CODE(Task_SpStageResultsBand), sizeof(struct SpResultsPiece), 0x2120, 0, NULL);
  p = TASK_DATA(bandTask);
  p->frame = 0;
  p->countFrames = countFrames;
  p->scroll = 0;
  p->box.qUnkA = 240;
  p->box.unkC = 126;
  p->box.unkE = 8;
  p->box.unk10 = 8;
  p->box.unk12 = 14;
  p->box.unk16 = 1;
  p->box.unk8 = 10;
  p->won = won;
  p->emeralds = emeralds;
  p->continues = continues;
  p->rings = rings;
  p->bonus = bonus;
  p->total = 0;

  stripeTask = TaskCreate(CODE(Task_SpStageResultsStripe), sizeof(struct SpResultsPiece), 0x2120, 0, NULL);
  p = TASK_DATA(stripeTask);
  p->frame = 0;
  p->countFrames = countFrames;
  p->scroll = 0;
  p->box.qUnkA = 256;
  p->box.unkC = 128;
  p->box.unkE = 9;
  p->box.unk10 = 2;
  p->box.unk12 = 15;
  p->box.unk16 = 1;
  p->box.unk8 = 0;
  p->won = won;
  p->emeralds = emeralds;
  p->continues = continues;
  p->rings = rings;
  p->bonus = bonus;
  p->total = 0;

  continuesTask = TaskCreate(CODE(Task_SpStageResultsContinues), sizeof(struct SpResultsPiece), 0x2120, 0, NULL);
  p = TASK_DATA(continuesTask);
  p->frame = 0;
  p->countFrames = countFrames;
  p->scroll = 0;
  tt = (struct UiTurnedText *)&p->box;
  tt->scaleX = 0x100;
  tt->scaleY = 0;
  tt->rotation = 0;
  tt->set = 0;
  tt->x = 57;
  tt->y = 73;
  tt->length = 3;
  tt->slot = 3;
  tt->palette = 14;
  tt->unk16 = 1;
  tt->order = 24;
  p->won = won;
  p->emeralds = emeralds;
  p->continues = continues;
  p->rings = rings;
  p->bonus = bonus;
  p->total = 0;

  totalTask = TaskCreate(CODE(Task_SpStageResultsTotal), sizeof(struct SpResultsPiece), 0x2120, 0, NULL);
  p = TASK_DATA(totalTask);
  p->frame = 0;
  p->countFrames = countFrames;
  p->scroll = 0;
  tt = (struct UiTurnedText *)&p->box;
  tt->scaleX = 0x100;
  tt->scaleY = 0;
  tt->rotation = 0;
  tt->set = 1;
  tt->x = 57;
  tt->y = 57;
  tt->length = 3;
  tt->slot = 3;
  tt->palette = 14;
  tt->unk16 = 1;
  tt->order = 16;
  p->won = won;
  p->emeralds = emeralds;
  p->continues = continues;
  p->rings = rings;
  p->bonus = bonus;
  p->total = 0;

  bonusTask = TaskCreate(CODE(Task_SpStageResultsBonus), sizeof(struct SpResultsPiece), 0x2120, 0, NULL);
  p = TASK_DATA(bonusTask);
  p->frame = 0;
  p->countFrames = countFrames;
  p->scroll = 0;
  tt = (struct UiTurnedText *)&p->box;
  tt->scaleX = 0x100;
  tt->scaleY = 0;
  tt->rotation = 0;
  tt->set = 2;
  tt->x = 57;
  tt->y = 57;
  tt->length = 3;
  tt->slot = 3;
  tt->palette = 14;
  tt->unk16 = 1;
  tt->order = 8;
  p->won = won;
  p->emeralds = emeralds;
  p->continues = continues;
  p->rings = rings;
  p->bonus = bonus;
  p->total = 0;

  ringsTask = TaskCreate(CODE(Task_SpStageResultsRings), sizeof(struct SpResultsPiece), 0x2120, 0, NULL);
  p = TASK_DATA(ringsTask);
  p->frame = 0;
  p->countFrames = countFrames;
  p->scroll = 0;
  tt = (struct UiTurnedText *)&p->box;
  tt->scaleX = 0x100;
  tt->scaleY = 0;
  tt->rotation = 0;
  tt->set = 3;
  tt->x = 57;
  tt->y = 57;
  tt->length = 3;
  tt->slot = 3;
  tt->palette = 14;
  tt->unk16 = 1;
  tt->order = 0;
  p->won = won;
  p->emeralds = emeralds;
  p->continues = continues;
  p->rings = rings;
  p->bonus = bonus;
  p->total = 0;

  emeraldsTask = TaskCreate(CODE(Task_SpStageResultsEmeralds), sizeof(struct SpResultsPiece), 0x2120, 0, NULL);
  p = TASK_DATA(emeraldsTask);
  p->frame = 0;
  p->countFrames = countFrames;
  p->scroll = 0;
  p->box.qUnkA = 0;
  p->box.unkC = 41;
  p->box.unkE = 1;
  p->box.unk10 = 4;
  p->box.unk12 = 13;
  p->box.unk16 = 1;
  p->box.unk8 = 0;
  p->won = won;
  p->emeralds = emeralds;
  p->continues = continues;
  p->rings = rings;
  p->bonus = bonus;
  p->total = 0;

  mainTask = TaskCreate(CODE(Task_SpStageResultsMain), sizeof(struct SpResultsMain), 0x2100, 0,
                        CODE(TaskDestructor_SpStageResults));
  m = TASK_DATA(mainTask);
  m->frame = 0;
  m->countFrames = countFrames;
  m->bandTask = bandTask;
  m->stripeTask = stripeTask;
  m->continuesTask = continuesTask;
  m->totalTask = totalTask;
  m->bonusTask = bonusTask;
  m->ringsTask = ringsTask;
  m->emeraldsTask = emeraldsTask;

  gBgSprites_Unknown1[0] = 0;
  gBgSprites_Unknown2[0][0] = 0;
  gBgSprites_Unknown2[0][1] = 0;
  gBgSprites_Unknown2[0][2] = 0xFF;
  gBgSprites_Unknown2[0][3] = 0x20;
  gBgSprites_Unknown1[1] = 0;
  gBgSprites_Unknown2[1][0] = 0;
  gBgSprites_Unknown2[1][1] = 0;
  gBgSprites_Unknown2[1][2] = 0xFF;
  gBgSprites_Unknown2[1][3] = 0x20;
  gBgSprites_Unknown1[2] = 0;
  gBgSprites_Unknown2[2][0] = 0;
  gBgSprites_Unknown2[2][1] = 0;
  gBgSprites_Unknown2[2][2] = 0xFF;
  gBgSprites_Unknown2[2][3] = 0x20;
  gBgSprites_Unknown1[3] = 0;
  gBgSprites_Unknown2[3][0] = 0;
  gBgSprites_Unknown2[3][1] = 0;
  gBgSprites_Unknown2[3][2] = 0xFF;
  gBgSprites_Unknown2[3][3] = 0x20;

  SpStageResultsLoadGfx(showWin);
}

/** Task_SpStageResultsMain, 0x0805D4BC: updates all row timers, counts ring and emerald points into total, plays
 *  tally sounds, and returns to the act when done. */
void Task_SpStageResultsMain(void) {
  struct SpResultsMain *m = TASK_DATA(gCurTask);
  struct SpResultsPiece *band = TASK_DATA(m->bandTask);
  struct SpResultsPiece *stripe = TASK_DATA(m->stripeTask);
  struct SpResultsPiece *continues = TASK_DATA(m->continuesTask);
  struct SpResultsPiece *total = TASK_DATA(m->totalTask);
  struct SpResultsPiece *bonus = TASK_DATA(m->bonusTask);
  struct SpResultsPiece *rings = TASK_DATA(m->ringsTask);
  struct SpResultsPiece *emeralds = TASK_DATA(m->emeraldsTask);
#ifdef MATCHING
  asm("" : "+l"(bonus), "+l"(rings), "+l"(total) : : "r12");
  asm("" : "+l"(total));
#endif

  band->frame = m->frame;
  stripe->frame = m->frame;
  continues->frame = m->frame;
  total->frame = m->frame;
  bonus->frame = m->frame;
  rings->frame = m->frame;
  emeralds->frame = m->frame;

  if (m->frame > 169) {
    if (rings->rings != 0) {
      rings->rings--;
      if (rings->rings == 0) {
        rings->rings = 0;
      }
      total->total += 100;
    }
    if (bonus->bonus != 0) {
      bonus->bonus -= 100;
      total->total += 100;
    }
  }

  if (m->countFrames + 615 < ++m->frame) {
    u32 savedTime;
    gStagePlayer.spawnX -= 16;
    gStagePlayer.spawnY -= 16;
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
    savedTime = gUnknown_03005034;
    StageInit();
    gStagePlayer.spawnX = gUnknown_03005058;
    gStagePlayer.spawnY = gUnknown_03005064;
    gStagePlayer.unk6D[1] = 1;
    gUnknown_03005034 = savedTime;
  } else {
    if (m->frame == m->countFrames + 170) {
      if (continues->continues != 0) {
        m4aSongNumStart(154);
      } else {
        m4aSongNumStart(141);
      }
    }

    if (m->frame > 170 && m->frame < m->countFrames + 170 && Mod(m->frame, 4) == 0) {
      m4aSongNumStart(140);
    }
  }
}

/** Task_SpStageResultsBand, 0x0805D650: slides the results band into place, up to the top, and off left. */
void Task_SpStageResultsBand(void) {
  struct SpResultsPiece *p = TASK_DATA(gCurTask);
  s16 frame = p->frame;

  if (frame > p->countFrames + 545) {
    if (p->box.qUnkA < -32) {
      p->box.qUnkA += 32;
      if (p->box.unkE != 0) {
        p->box.unkE--;
      }
    }
    p->box.qUnkA -= 26;
  } else if (frame > 49) {
    p->box.unkC = 17;
  } else if (frame > 33) {
    p->box.unkC -= 6;
  } else if (frame > 25) {
    p->box.qUnkA = -16;
  } else if (frame > 15) {
    p->box.qUnkA -= 26;
    if (p->box.qUnkA < -16) {
      p->box.qUnkA = -16;
    }
  }

  sub_8052F78(gUnknown_08681554, &p->box);
}

/** Task_SpStageResultsStripe, 0x0805D6EC: scrolls the repeating ten-glyph results stripe along the band. */
void Task_SpStageResultsStripe(void) {
  char text[31];
  struct SpResultsPiece *p;
  s16 frame;

  memcpy(text, gUnknown_08681560, 31);
  p = TASK_DATA(gCurTask);
  frame = p->frame;

  if (frame > p->countFrames + 545) {
    p->box.qUnkA -= 28;
    if (p->box.qUnkA < -31) {
      if (p->box.unkE != 0) {
        p->box.unkE--;
      }
      p->box.qUnkA += 32;
      p->scroll = Mod(p->scroll + 1, 10);
    }
    sub_8052F78(&text[p->scroll], &p->box);
  } else if (frame > 49) {
    p->box.unkC = 19;
    p->box.qUnkA -= 2;
    if (p->box.qUnkA < -31) {
      p->box.qUnkA += 32;
      p->scroll = Mod(p->scroll + 1, 10);
    }
    sub_8052F78(&text[p->scroll], &p->box);
  } else if (frame > 33) {
    p->box.unkC -= 6;
    p->box.qUnkA -= 2;
    if (p->box.qUnkA < -31) {
      p->box.qUnkA += 32;
      p->scroll = Mod(p->scroll + 1, 10);
    }
    sub_8052F78(&text[p->scroll], &p->box);
  } else if (frame > 25) {
    p->box.qUnkA -= 2;
    p->box.unkE = 9;
    if (p->box.qUnkA < -31) {
      p->box.qUnkA += 32;
      p->scroll = Mod(p->scroll + 1, 10);
    }
    sub_8052F78(&text[p->scroll], &p->box);
  } else if (frame > 15) {
    p->box.qUnkA -= 28;
    if (p->box.qUnkA <= 239) {
      p->box.unkE = 9 - (p->box.qUnkA >> 5);
      if (p->box.qUnkA < -31) {
        p->box.qUnkA += 32;
        p->scroll = Mod(p->scroll + 1, 10);
      }
      sub_8052F78(&text[p->scroll], &p->box);
    }
  }
}

// a row's box as the turned text it is before it's still
#define TURNED(p) ((struct UiTurnedText *)&(p)->box)

// how far off the left a row has slid by now, once the count is over
#define ROW_SLIDE(p, slide)                                                                                            \
  if (p->frame > p->countFrames + 545) {                                                                               \
    s32 over = p->frame - 545;                                                                                         \
    slide = (over - p->countFrames) * 28;                                                                              \
  } else {                                                                                                             \
    slide = 0;                                                                                                         \
  }

// a row's points, `value`, whose digits are number `which`, against the right: at y once still, and by how tall they are before
#define DRAW_POINTS(which, value, yStill, yTurned)                                                                     \
  {                                                                                                                    \
    s16 slide;                                                                                                         \
    u8 first;                                                                                                          \
    struct SpResultsPiece *p = TASK_DATA(gCurTask);                                                                    \
    u16 keepX = TURNED(p)->x;                                                                                          \
    u16 keepY = TURNED(p)->y;                                                                                          \
                                                                                                                       \
    if (p->frame <= p->countFrames + 558) {                                                                            \
      ROW_SLIDE(p, slide);                                                                                             \
      TURNED(p)->slot = 6;                                                                                             \
      TURNED(p)->palette = 9;                                                                                          \
      SpStageResultsFormatDigits(which);                                                                               \
      for (first = 0; first < 7; first++) {                                                                            \
        if (p->digits[first] != 0x20) break;                                                                           \
      }                                                                                                                \
                                                                                                                       \
      if ((u16)TURNED(p)->scaleY == 0x100) {                                                                           \
        TURNED(p)->y = yStill;                                                                                         \
        if (value != 0) {                                                                                              \
          s32 right;                                                                                                   \
          s32 length = 7 - first;                                                                                      \
          TURNED(p)->length = length;                                                                                  \
          right = 195;                                                                                                 \
          right -= slide;                                                                                              \
          TURNED(p)->x = right - length * 8;                                                                           \
          sub_8052F78((const char *)&p->digits[first], &p->box);                                                       \
        } else {                                                                                                       \
          TURNED(p)->length = 1;                                                                                       \
          TURNED(p)->x = 187 - slide;                                                                                  \
          sub_8052F78(gUnknown_08681584, &p->box);                                                                     \
        }                                                                                                              \
      } else {                                                                                                         \
        s32 lower = Div((u16)TURNED(p)->scaleY, 25);                                                                   \
        s32 low = (u16)TURNED(p)->scaleY >> 4;                                                                         \
        TURNED(p)->y = yTurned - low - lower;                                                                          \
        if (value != 0) {                                                                                              \
          s32 length = 7 - first;                                                                                      \
          TURNED(p)->length = length;                                                                                  \
          TURNED(p)->x = (6 - length) * 8 + 143;                                                                       \
          UiDrawTextTurned(&p->digits[first], TURNED(p));                                                              \
        } else {                                                                                                       \
          TURNED(p)->length = 1;                                                                                       \
          TURNED(p)->x = 183;                                                                                          \
          UiDrawTextTurned((const u8 *)gUnknown_08681584, TURNED(p));                                                  \
        }                                                                                                              \
      }                                                                                                                \
      TURNED(p)->x = keepX;                                                                                            \
      TURNED(p)->y = keepY;                                                                                            \
    }                                                                                                                  \
  }

/** SpStageResultsDrawContinuesNumber, 0x0805D7E8: draws the continues won beside their label. */
void SpStageResultsDrawContinuesNumber(void) {
  s16 slide;
  u8 first;
  struct SpResultsPiece *p = TASK_DATA(gCurTask);
  u16 keepX = TURNED(p)->x;
  u16 keepY = TURNED(p)->y;

  if (p->frame <= p->countFrames + 558) {
    ROW_SLIDE(p, slide);
    SpStageResultsFormatDigits(3);
    for (first = 0; first < 7; first++) {
      if (p->digits[first] != 0x20) break;
    }

    if ((u16)TURNED(p)->scaleY == 0x100) {
      TURNED(p)->y = 126;
      TURNED(p)->length = 1;
      TURNED(p)->x = 179 - slide;
#ifndef MATCHING
      // with the bugs fixed a number of two or three digits shows them all, the first after its +N in the labels'
      // picture, which has one of each, and the rest in the numbers' font, where the cartridge shows the first alone
      // (special/results.js)
      extern int sa_fixes_on(void);
      if (sa_fixes_on() && first < 6) {
        u8 more = 6 - first, i;
        u16 slot = TURNED(p)->slot, palette = TURNED(p)->palette;
        TURNED(p)->x -= more * 8;
        sub_8052F78((const char *)&p->digits[first], &p->box);
        for (i = first + 1; i < 7; i++) {
          if (p->digits[i] >= 0x2B) p->digits[i] -= 11;
        }
        TURNED(p)->slot = 6;
        TURNED(p)->palette = 9;
        TURNED(p)->length = more;
        TURNED(p)->x += 16;
        sub_8052F78((const char *)&p->digits[first + 1], &p->box);
        TURNED(p)->slot = slot;
        TURNED(p)->palette = palette;
      } else
#endif
      sub_8052F78((const char *)&p->digits[first], &p->box);
    } else {
      s32 lower = Div((u16)TURNED(p)->scaleY, 25);
      s32 low = (u16)TURNED(p)->scaleY / 16;
      TURNED(p)->y = 143 - low - lower;
      TURNED(p)->length = 1;
      TURNED(p)->x = 163;
      UiDrawTextTurned(&p->digits[first], TURNED(p));
    }

    TURNED(p)->x = keepX;
    TURNED(p)->y = keepY;
  }
}

/** Task_SpStageResultsContinues, 0x0805D8B8: scales and displays the continues row once the point tally ends. */
void Task_SpStageResultsContinues(void) {
  struct SpResultsPiece *p = TASK_DATA(gCurTask);
  u16 frame = p->frame;

  if (p->continues == 0) return;
  if ((s16)frame < p->countFrames + 170) return;

  p->box.unkE = 3;
  p->box.unk10 = 3;
  p->box.unk12 = 14;

  if ((s16)frame > p->countFrames + 545) {
    p->box.unkC = 129;
    p->box.qUnkA -= 28;
    if (p->box.qUnkA < -128) {
      p->box.unkE = 0;
      p->box.qUnkA = -128;
    } else {
      sub_8052F78(gUnknown_08681580, &p->box);
    }
    SpStageResultsDrawContinuesNumber();
  } else if ((s16)frame > 39) {
    ((struct UiTurnedText *)&p->box)->scaleY += 32;
    if ((u16)((struct UiTurnedText *)&p->box)->scaleY >= 0x100) {
      ((struct UiTurnedText *)&p->box)->scaleY = 0x100;
      p->box.qUnkA = 41;
      p->box.unkC = 129;
      sub_8052F78(gUnknown_08681580, &p->box);
    } else {
      p->box.qUnkA = 25;
      p->box.unkC = 139 - ((u16)((struct UiTurnedText *)&p->box)->scaleY >> 4);
      UiDrawTextTurned((const u8 *)gUnknown_08681580, (struct UiTurnedText *)&p->box);
    }
    SpStageResultsDrawContinuesNumber();
  } else if ((s16)frame > 33) {
    p->box.qUnkA = 25;
    p->box.unkC = 139 - ((u16)((struct UiTurnedText *)&p->box)->scaleY >> 4);
    ((struct UiTurnedText *)&p->box)->scaleY += 32;
    UiDrawTextTurned((const u8 *)gUnknown_08681580, (struct UiTurnedText *)&p->box);
    SpStageResultsDrawContinuesNumber();
  }
}

/** SpStageResultsDrawTotalNumber, 0x0805D9B0: draws the total's points beside their label. */
void SpStageResultsDrawTotalNumber(void) {
  DRAW_POINTS(2, p->total, 106, 119);
}

/** Task_SpStageResultsTotal, 0x0805DAD0: scales and displays the total score label and digits. */
void Task_SpStageResultsTotal(void) {
  struct SpResultsPiece *p = TASK_DATA(gCurTask);
  s16 frame = p->frame;

  p->box.unkE = 3;
  p->box.unk10 = 3;
  p->box.unk12 = 14;

  if (frame > p->countFrames + 545) {
    p->box.unkC = 109;
    p->box.qUnkA -= 28;
    if (p->box.qUnkA < -128) {
      p->box.unkE = 0;
      p->box.qUnkA = -128;
    } else {
      sub_8052F78(gUnknown_08681588, &p->box);
    }
    SpStageResultsDrawTotalNumber();
  } else if (frame > 45) {
    ((struct UiTurnedText *)&p->box)->scaleY += 32;
    if ((u16)((struct UiTurnedText *)&p->box)->scaleY >= 0x100) {
      ((struct UiTurnedText *)&p->box)->scaleY = 0x100;
      p->box.qUnkA = 41;
      p->box.unkC = 109;
      sub_8052F78(gUnknown_08681588, &p->box);
    } else {
      p->box.qUnkA = 25;
      p->box.unkC = 119 - ((u16)((struct UiTurnedText *)&p->box)->scaleY >> 4);
      UiDrawTextTurned((const u8 *)gUnknown_08681588, (struct UiTurnedText *)&p->box);
    }
    SpStageResultsDrawTotalNumber();
  } else if (frame > 39) {
    p->box.qUnkA = 25;
    p->box.unkC = 119 - ((u16)((struct UiTurnedText *)&p->box)->scaleY >> 4);
    ((struct UiTurnedText *)&p->box)->scaleY += 32;
    if ((u16)((struct UiTurnedText *)&p->box)->scaleY >= 0x100) {
      ((struct UiTurnedText *)&p->box)->scaleY = 0x100;
    }
    UiDrawTextTurned((const u8 *)gUnknown_08681588, (struct UiTurnedText *)&p->box);
    SpStageResultsDrawTotalNumber();
  }
}

/** SpStageResultsDrawBonusNumber, 0x0805DBBC: draws the emerald's points beside their label. */
void SpStageResultsDrawBonusNumber(void) {
  DRAW_POINTS(1, p->bonus, 88, 101);
}

/** Task_SpStageResultsBonus, 0x0805DCDC: scales and displays the emerald bonus row when the emerald was won. */
void Task_SpStageResultsBonus(void) {
  struct SpResultsPiece *p = TASK_DATA(gCurTask);
  u16 frame = p->frame;

  if (p->won == 0) return;

  p->box.unkE = 3;
  p->box.unk10 = 3;
  p->box.unk12 = 14;

  if ((s16)frame > p->countFrames + 545) {
    p->box.unkC = 91;
    p->box.qUnkA -= 28;
    if (p->box.qUnkA < -128) {
      p->box.unkE = 0;
      p->box.qUnkA = -128;
    } else {
      sub_8052F78(gUnknown_0868158C, &p->box);
    }
    SpStageResultsDrawBonusNumber();
  } else if ((s16)frame > 51) {
    ((struct UiTurnedText *)&p->box)->scaleY += 32;
    if ((u16)((struct UiTurnedText *)&p->box)->scaleY >= 0x100) {
      ((struct UiTurnedText *)&p->box)->scaleY = 0x100;
      p->box.qUnkA = 41;
      p->box.unkC = 91;
      sub_8052F78(gUnknown_0868158C, &p->box);
    } else {
      p->box.qUnkA = 25;
      p->box.unkC = 101 - ((u16)((struct UiTurnedText *)&p->box)->scaleY >> 4);
      UiDrawTextTurned((const u8 *)gUnknown_0868158C, (struct UiTurnedText *)&p->box);
    }
    SpStageResultsDrawBonusNumber();
  } else if ((s16)frame > 45) {
    p->box.qUnkA = 25;
    p->box.unkC = 101 - ((u16)((struct UiTurnedText *)&p->box)->scaleY >> 4);
    ((struct UiTurnedText *)&p->box)->scaleY += 32;
    if ((u16)((struct UiTurnedText *)&p->box)->scaleY >= 0x100) {
      ((struct UiTurnedText *)&p->box)->scaleY = 0x100;
    }
    UiDrawTextTurned((const u8 *)gUnknown_0868158C, (struct UiTurnedText *)&p->box);
    SpStageResultsDrawBonusNumber();
  }
}

/** SpStageResultsDrawRingsNumber, 0x0805DDD8: draws the rings' points beside their label. */
void SpStageResultsDrawRingsNumber(void) {
  DRAW_POINTS(0, p->rings, 70, 83);
}

/** Task_SpStageResultsRings, 0x0805DEF8: scales and displays the rings label and ring bonus digits. */
void Task_SpStageResultsRings(void) {
  struct SpResultsPiece *p = TASK_DATA(gCurTask);
  s16 frame = p->frame;

  p->box.unkE = 3;
  p->box.unk10 = 3;
  p->box.unk12 = 14;

  if (frame > p->countFrames + 545) {
    p->box.unkC = 73;
    p->box.qUnkA -= 28;
    if (p->box.qUnkA < -128) {
      p->box.unkE = 0;
      p->box.qUnkA = -128;
    } else {
      sub_8052F78(gUnknown_08681590, &p->box);
    }
    SpStageResultsDrawRingsNumber();
  } else if (frame > 57) {
    ((struct UiTurnedText *)&p->box)->scaleY += 32;
    if ((u16)((struct UiTurnedText *)&p->box)->scaleY >= 0x100) {
      ((struct UiTurnedText *)&p->box)->scaleY = 0x100;
      p->box.qUnkA = 41;
      p->box.unkC = 73;
      sub_8052F78(gUnknown_08681590, &p->box);
    } else {
      p->box.qUnkA = 25;
      p->box.unkC = 83 - ((u16)((struct UiTurnedText *)&p->box)->scaleY >> 4);
      UiDrawTextTurned((const u8 *)gUnknown_08681590, (struct UiTurnedText *)&p->box);
    }
    SpStageResultsDrawRingsNumber();
  } else if (frame > 51) {
    p->box.qUnkA = 25;
    p->box.unkC = 83 - ((u16)((struct UiTurnedText *)&p->box)->scaleY >> 4);
    ((struct UiTurnedText *)&p->box)->scaleY += 32;
    if ((u16)((struct UiTurnedText *)&p->box)->scaleY >= 0x100) {
      ((struct UiTurnedText *)&p->box)->scaleY = 0x100;
    }
    UiDrawTextTurned((const u8 *)gUnknown_08681590, (struct UiTurnedText *)&p->box);
    SpStageResultsDrawRingsNumber();
  }
}

/** Task_SpStageResultsEmeralds, 0x0805DFE4: slides the seven chaos emerald icons in from the right, holds them, and
 *  slides them off left. */
void Task_SpStageResultsEmeralds(void) {
  s32 scaled;
  s32 top;
  u16 frame;
  u16 since;
  u8 i;

  struct SpResultsPiece *p = TASK_DATA(gCurTask);

  frame = p->frame;
  if (frame > (p->countFrames + 545)) {
    s32 v = frame;
    s16 w;
    s32 x;
    v -= 545;
    since = (u16)(v - p->countFrames);
    scaled = (since * 0x1C) << 16;
    i = 0;
    since = scaled >> 16;
    x = ((scaled >>= 16) - 5);
    for (i = 0; i < 7; i++) {
      s32 var;
      p->box.qUnkA = ((i << 5) - x);
      var = since - 5;
      if (((i << 5) - var) > -0x20) {
        if (((p->emeralds >> i) & 1)) {
          p->box.unk12 = (u16)(0xD - (i >> 1));
          if (i & 1) {
            sub_8052F78(gUnknown_08681594, &p->box);
          } else {
            sub_8052F78(gUnknown_08681584, &p->box);
          }
        } else {
          p->box.unk12 = 0xB;
          sub_8052F78(gUnknown_08681598, &p->box);
        }
      }
    }
  } else if ((u32)frame > 0x86) {
    for (i = 0; i < 7; i++) {
      p->box.qUnkA = (i << 5) + 5;
      if ((p->emeralds >> i) & 1) {
        p->box.unk12 = (13 - (i >> 1));
        if (i & 1) {
          sub_8052F78(gUnknown_08681594, &p->box);
        } else {
          sub_8052F78(gUnknown_08681584, &p->box);
        }
      } else {
        p->box.unk12 = 0xB;
        sub_8052F78(gUnknown_08681598, &p->box);
      }
    }
  } else if (frame > 0x31) {
    for (i = 0; i < 7; i++) {
      since = (frame - 0x31);
      scaled = i * 5;
      if (since >= scaled) {
        since = (since - scaled);
        if (since > 50) {
          since = 50;
        }
        top = Div(gSineTable[256], 80);
        p->box.qUnkA = ((i << 5) + (top + 5)) - Div(gSineTable[since * 5], 80);
        if ((p->emeralds >> i) & 1) {
          p->box.unk12 = (u16)(0xD - (i >> 1));
          if (i & 1) {
            sub_8052F78(gUnknown_08681594, &p->box);
          } else {
            sub_8052F78(gUnknown_08681584, &p->box);
          }
        } else {
          p->box.unk12 = 0xB;
          sub_8052F78(gUnknown_08681598, &p->box);
        }
      }
    }
  }
}

/** TaskDestructor_SpStageResults, 0x0805E1B0: empty destructor for the results controller task. */
void TaskDestructor_SpStageResults(struct Task *t) {
}
