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
  /* 0x20 */ s16 frame;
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
  gfx.vramC = (u8 *)(OBJ_VRAM0 + 0x77A0);
  gfx.unk2A = 0xD;
  gfx.unk0.unk4 = gUiGraphics[16].unk8;
  gfx.unk0.unk8 = gUiGraphics[16].unkC;
  gfx.unk0.unk9 = gUiGraphics[16].unk10;
  gfx.unk0.unkA = gUiGraphics[16].unk14;
  gfx.unk0.unkB = gUiGraphics[16].unk18;
  sub_80528AC(&gfx);

  if (won != 0) {
    LOAD_RES_GFX(gfx, 51, 2, 0x69A0, 0xE00, 0x20, 15, 0xD, 0);
    LOAD_RES_GFX(gfx, gSelectedCharacter + 11, 2, 0x63A0, 0x600, 0xC, 15, 0xD, 0);
  } else {
    LOAD_RES_GFX(gfx, 53, 2, 0x63A0, 0x1400, 0x20, 15, 0xD, 0);
  }

  LOAD_RES_GFX(gfx, 52, 3, 0x52A0, 0x1100, 0x20, 14, 0xD, 0);
  LOAD_RES_GFX(gfx, 54, 4, 0x4CA0, 0x600, 0x20, 13, 0xD, 0);
  LOAD_RES_GFX(gfx, 56, 5, 0x4CA0, 0x20, 0x20, 12, 0xC, 0);
  LOAD_RES_GFX(gfx, 57, 5, 0x4CA0, 0x20, 0x20, 11, 0xC, 0);
  LOAD_RES_GFX(gfx, 58, 5, 0x4CA0, 0x20, 0x20, 10, 0xC, 0);
  LOAD_RES_GFX(gfx, 0, 6, 0x4A20, 0x280, 0x20, 9, 0xD, 0x400);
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

/** SpStageResultsDrawTotalNumber, 0x0805D9B0: draws the right-aligned total score digits beside the total label. */
void SpStageResultsDrawTotalNumber(void) {
  struct SpResultsPiece *p = TASK_DATA(gCurTask);
  struct UiTurnedText *tt = (struct UiTurnedText *)&p->box;
  s16 keepX = p->box.qUnkA;
  s16 keepY = p->box.unkC;
  u16 frame = p->frame;
  s16 slide;
  u8 first;

  if (frame > p->countFrames + 558) return;

  if (frame > p->countFrames + 545) {
    slide = (frame - 545 - p->countFrames) * 28;
  } else {
    slide = 0;
  }

  p->box.unk10 = 6;
  p->box.unk12 = 9;
  SpStageResultsFormatDigits(2);

  first = 0;
  while (p->digits[first] == 0x20) {
    first++;
    if (first > 6) break;
  }

  if ((u16)tt->scaleY == 0x100) {
    p->box.unkC = 106;
    if (p->total != 0) {
      p->box.unkE = 7 - first;
      p->box.qUnkA = 195 - slide - p->box.unkE * 8;
      sub_8052F78((const char *)&p->digits[first], &p->box);
    } else {
      p->box.unkE = 1;
      p->box.qUnkA = 187 - slide;
      sub_8052F78(gUnknown_08681584, &p->box);
    }
  } else {
    p->box.unkC = 119 - ((u16)tt->scaleY >> 4) - Div((u16)tt->scaleY, 25);
    if (p->total != 0) {
      p->box.unkE = 7 - first;
      p->box.qUnkA = (6 - p->box.unkE) * 8 + 143;
      UiDrawTextTurned(&p->digits[first], tt);
    } else {
      p->box.unkE = 1;
      p->box.qUnkA = 183;
      UiDrawTextTurned((const u8 *)gUnknown_08681584, tt);
    }
  }

  p->box.qUnkA = keepX;
  p->box.unkC = keepY;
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

/** SpStageResultsDrawRingsNumber, 0x0805DDD8: draws the right-aligned ring bonus digits beside the rings label. */
void SpStageResultsDrawRingsNumber(void) {
  struct SpResultsPiece *p = TASK_DATA(gCurTask);
  struct UiTurnedText *tt = (struct UiTurnedText *)&p->box;
  s16 keepX = p->box.qUnkA;
  s16 keepY = p->box.unkC;
  u16 frame = p->frame;
  s16 slide;
  u8 first;

  if (frame > p->countFrames + 558) return;

  if (frame > p->countFrames + 545) {
    slide = (frame - 545 - p->countFrames) * 28;
  } else {
    slide = 0;
  }

  p->box.unk10 = 6;
  p->box.unk12 = 9;
  SpStageResultsFormatDigits(0);

  first = 0;
  while (p->digits[first] == 0x20) {
    first++;
    if (first > 6) break;
  }

  if ((u16)tt->scaleY == 0x100) {
    p->box.unkC = 70;
    if (p->rings != 0) {
      p->box.unkE = 7 - first;
      p->box.qUnkA = 195 - slide - p->box.unkE * 8;
      sub_8052F78((const char *)&p->digits[first], &p->box);
    } else {
      p->box.unkE = 1;
      p->box.qUnkA = 187 - slide;
      sub_8052F78(gUnknown_08681584, &p->box);
    }
  } else {
    p->box.unkC = 83 - ((u16)tt->scaleY >> 4) - ((u16)tt->scaleY / 25u);
    if (p->rings != 0) {
      p->box.unkE = 7 - first;
      p->box.qUnkA = (6 - p->box.unkE) * 8 + 143;
      UiDrawTextTurned(&p->digits[first], tt);
    } else {
      p->box.unkE = 1;
      p->box.qUnkA = 183;
      UiDrawTextTurned((const u8 *)gUnknown_08681584, tt);
    }
  }

  p->box.qUnkA = keepX;
  p->box.unkC = keepY;
}

/** Task_SpStageResultsRings, 0x0805DEF8: scales and displays the rings label and ring bonus digits. */
void Task_SpStageResultsRings(void) {
  struct SpResultsPiece *p = TASK_DATA(gCurTask);
  struct UiTurnedText *tt = (struct UiTurnedText *)&p->box;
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
    tt->scaleY += 32;
    if ((u16)tt->scaleY >= 0x100) {
      tt->scaleY = 0x100;
      p->box.qUnkA = 41;
      p->box.unkC = 73;
      sub_8052F78(gUnknown_08681590, &p->box);
    } else {
      p->box.qUnkA = 25;
      p->box.unkC = 83 - ((u16)tt->scaleY >> 4);
      UiDrawTextTurned((const u8 *)gUnknown_08681590, tt);
    }
    SpStageResultsDrawRingsNumber();
  } else if (frame > 51) {
    p->box.qUnkA = 25;
    p->box.unkC = 83 - ((u16)tt->scaleY >> 4);
    tt->scaleY += 32;
    if ((u16)tt->scaleY >= 0x100) {
      tt->scaleY = 0x100;
    }
    UiDrawTextTurned((const u8 *)gUnknown_08681590, tt);
    SpStageResultsDrawRingsNumber();
  }
}

/** Task_SpStageResultsEmeralds, 0x0805DFE4: slides the seven chaos emerald icons in from the right, holds them, and
 *  slides them off left. */
void Task_SpStageResultsEmeralds(void) {
  struct SpResultsPiece *p = TASK_DATA(gCurTask);
  u16 frame = p->frame;
  u8 i;

  if (frame > p->countFrames + 545) {
    u16 left = (u16)(frame - 545 - p->countFrames) * 28;
    for (i = 0; i < 7; i++) {
      p->box.qUnkA = (i << 5) - ((s16)left - 5);
      if ((i << 5) - (left - 5) > -32) {
        if ((p->emeralds >> i) & 1) {
          p->box.unk12 = 13 - (i >> 1);
          if (i & 1) {
            sub_8052F78(gUnknown_08681594, &p->box);
          } else {
            sub_8052F78(gUnknown_08681584, &p->box);
          }
        } else {
          p->box.unk12 = 11;
          sub_8052F78(gUnknown_08681598, &p->box);
        }
      }
    }
  } else if (frame > 134) {
    for (i = 0; i < 7; i++) {
      p->box.qUnkA = (i << 5) + 5;
      if ((p->emeralds >> i) & 1) {
        p->box.unk12 = 13 - (i >> 1);
        if (i & 1) {
          sub_8052F78(gUnknown_08681594, &p->box);
        } else {
          sub_8052F78(gUnknown_08681584, &p->box);
        }
      } else {
        p->box.unk12 = 11;
        sub_8052F78(gUnknown_08681598, &p->box);
      }
    }
  } else if (frame > 49) {
    for (i = 0; i < 7; i++) {
      u16 k = frame - 49;
      if (k < i * 5) continue;
      k -= i * 5;
      if (k > 50) k = 50;
      p->box.qUnkA = (i << 5) + (u32)gSineTable[256] / 80u + 5 - (u32)gSineTable[k * 5] / 80u;
      if ((p->emeralds >> i) & 1) {
        p->box.unk12 = 13 - (i >> 1);
        if (i & 1) {
          sub_8052F78(gUnknown_08681594, &p->box);
        } else {
          sub_8052F78(gUnknown_08681584, &p->box);
        }
      } else {
        p->box.unk12 = 11;
        sub_8052F78(gUnknown_08681598, &p->box);
      }
    }
  }
}

/** TaskDestructor_SpStageResults, 0x0805E1B0: empty destructor for the results controller task. */
void TaskDestructor_SpStageResults(struct Task *t) {
}
