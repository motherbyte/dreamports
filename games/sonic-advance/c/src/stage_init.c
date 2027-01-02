// Stage startup, camera setup, and BIOS RLE helper in C.
#include "stage_init.h"
#include "secret_base.h"
#include "time.h"
#ifdef MATCHING
void *memcpy(void *, const void *, unsigned int);
void RLUnCompWram(const void *src, void *dest) __attribute__((naked));
#else
#include "stack.h"
void *memcpy(void *dest, const void *src, unsigned long n);
#endif

typedef void (*VoidFunc)(void);
extern const s8 gUnknown_084A6BF0[][4];
extern const struct Background gUnknown_084A6A60[3];
extern const struct Collision *const gUnknown_084A6DA4[];
extern void (*const gUnknown_084A6BA8[])(s32, s32);
extern const VoidFunc gUnknown_084A6B60[];

/** RLUnCompWram, 0x080997FC: BIOS run-length decompression to work memory (SWI 0x14). */
void RLUnCompWram(const void *src, void *dest) {
#ifdef MATCHING
  asm("swi 20\n\tbx lr");
#else
  const u8 *in = (const u8 *)src;
  u8 *out = (u8 *)dest;
  u32 remaining = ((u32)in[1]) | ((u32)in[2] << 8) | ((u32)in[3] << 16);
  gba_stack_swi(20, GBA_STACK_NONE);
  in += 4;
  while (remaining > 0) {
    u8 flag = *in++;
    if (flag & 0x80) {
      u32 len = (flag & 0x7F) + 3;
      u8 value = *in++;
      while (len-- && remaining > 0) {
        *out++ = value;
        remaining--;
      }
    } else {
      u32 len = (flag & 0x7F) + 1;
      while (len-- && remaining > 0) {
        *out++ = *in++;
        remaining--;
      }
    }
  }
  while (((uintptr_t)out & 3) != 0)
    *out++ = 0;
  // the emulator decompresses it at once, and the swi takes all its time
  if (gba_clock_swi(0x080997FC, 20, (u32)src, (u32)dest, 0, NULL) == 0) TIME(0x080997FE, 0x080997FE, BACK);
#endif
}

/** sub_803DC98, 0x0803DC98: starts the stage clear / intro sprites and plays song 12. */
void sub_803DC98(void) {
  TIME(0x0803DC98, 0x0803DCA8, 0x0800CF05);
  sub_800CF04(0x2000, 0x32E, 0, NULL);
  TIME(0x0803DCAA, 0x0803DCB4, 0x0800CF05);
  sub_800CF04(0x2000, 0x32F, 0, NULL);
  TIME(0x0803DCB6, 0x0803DCBA, 0x080977E5);
  m4aSongNumStart(12);
  TIME(0x0803DCBC, 0x0803DCC0, BACK);
}

/** StageInit_Zone1Act2, 0x0803DCCC: Neo Green Hill act 2's own start: its four background animations, the camera
 *  stopped 768 pixels short of the act's right end in a game of one player, and its song. */
void StageInit_Zone1Act2(void) {
  TIME(0x0803DCCC, 0x0803DCDC, 0x0800CF05);
  sub_800CF04(0x2000, 0x32E, 0, NULL);
  TIME(0x0803DCDE, 0x0803DCE8, 0x0800CF05);
  sub_800CF04(0x2000, 0x32F, 0, NULL);
  TIME(0x0803DCEA, 0x0803DCF8, 0x0800CF05);
  sub_800CF04(0x2000, 0x334, 1, NULL);
  TIME(0x0803DCFA, 0x0803DD04, 0x0800CF05);
  sub_800CF04(0x2000, 0x334, 0, NULL);

  TIME(0x0803DD06, 0x0803DD0C, gGameMode <= 1 ? 0x0803DD0F : 0x0803DD1F, IW);
  if (gGameMode <= 1) {
    gStageCamera.maxX = gRefCollision->pxWidth - 768;
    TIME(0x0803DD0E, 0x0803DD1C, 0x0803DD1F, IW, (u32)gRefCollision, IW);
  }

  TIME(0x0803DD1E, 0x0803DD22, 0x080977E5);
  m4aSongNumStart(13);
  TIME(0x0803DD24, 0x0803DD28, BACK);
}

/** StageInit_Zone2Act1, 0x0803DD44: Secret Base act 1's own start: its three background animations, and its song. */
void StageInit_Zone2Act1(void) {
  TIME(0x0803DD44, 0x0803DD54, 0x0800CF05);
  sub_800CF04(0x2000, 0x333, 0, NULL);
  TIME(0x0803DD56, 0x0803DD60, 0x0800CF05);
  sub_800CF04(0x2000, 0x34D, 0, NULL);
  TIME(0x0803DD62, 0x0803DD6C, 0x0800CF05);
  sub_800CF04(0x2000, 0x351, 0, NULL);
  TIME(0x0803DD6E, 0x0803DD72, 0x080977E5);
  m4aSongNumStart(14);
  TIME(0x0803DD74, 0x0803DD78, BACK);
}

/** StageInit_Zone4Act1, 0x0803DDCC: Ice Mountain act 1's own start: its two background animations, its water, and
 *  its song. */
void StageInit_Zone4Act1(void) {
  TIME(0x0803DDCC, 0x0803DDDC, 0x0800CF05);
  sub_800CF04(0x2000, 0x336, 0, NULL);
  TIME(0x0803DDDE, 0x0803DDE8, 0x0800CF05);
  sub_800CF04(0x2000, 0x335, 0, NULL);
  TIME(0x0803DDEA, 0x0803DDF2, 0x0804C5A5);
  InitWater(1546, 0x7F207F20, 0);
  TIME(0x0803DDF4, 0x0803DDF8, 0x080977E5);
  m4aSongNumStart(18);
  TIME(0x0803DDFA, 0x0803DDFE, BACK);
}

/** StageInit_Zone4Act2, 0x0803DE10: Ice Mountain act 2's own start: its two background animations, its water, and
 *  its song. */
void StageInit_Zone4Act2(void) {
  TIME(0x0803DE10, 0x0803DE20, 0x0800CF05);
  sub_800CF04(0x2000, 0x336, 0, NULL);
  TIME(0x0803DE22, 0x0803DE2C, 0x0800CF05);
  sub_800CF04(0x2000, 0x335, 0, NULL);
  TIME(0x0803DE2E, 0x0803DE38, 0x0804C5A5);
  InitWater(1664, 0x7F207F20, 0);
  TIME(0x0803DE3A, 0x0803DE3E, 0x080977E5);
  m4aSongNumStart(19);
  TIME(0x0803DE40, 0x0803DE44, BACK);
}

/** StageInit_Zone5Act1, 0x0803DE54: Angel Island act 1's own start: its background animation, and its song. */
void StageInit_Zone5Act1(void) {
  TIME(0x0803DE54, 0x0803DE62, 0x0800CF05);
  sub_800CF04(0x2000, 0x337, 0, NULL);
  TIME(0x0803DE64, 0x0803DE68, 0x080977E5);
  m4aSongNumStart(20);
  TIME(0x0803DE6A, 0x0803DE6C, BACK);
}

/** StageInit_Zone5Act2, 0x0803DE74: Angel Island act 2's own start: its background animation, and its song. */
void StageInit_Zone5Act2(void) {
  TIME(0x0803DE74, 0x0803DE82, 0x0800CF05);
  sub_800CF04(0x2000, 0x337, 0, NULL);
  TIME(0x0803DE84, 0x0803DE88, 0x080977E5);
  m4aSongNumStart(21);
  TIME(0x0803DE8A, 0x0803DE8C, BACK);
}

/** StageInit_Zone6Act1, 0x0803D9C4: Egg Rocket Zone's own start: its four background animations, its song, and, from
 *  each of its three checkpoints up, the camera's edge for that stage of the rocket, with the background over the
 *  sprites no more, and in a game of one player the clock counting down from five minutes. */
void StageInit_Zone6Act1(void) {
  TIME(0x0803D9C4, 0x0803D9D2, 0x0800CF05);
  sub_800CF04(0x2000, 0x347, 0, NULL);
  TIME(0x0803D9D6, 0x0803D9E0, 0x0800CF05);
  sub_800CF04(0x2000, 0x348, 0, NULL);
  TIME(0x0803D9E4, 0x0803D9EC, 0x0800CF05);
  sub_800CF04(0x2000, 0x349, 0, NULL);
  TIME(0x0803D9F0, 0x0803D9F8, 0x0800CF05);
  sub_800CF04(0x2000, 0x34A, 0, NULL);
  TIME(0x0803D9FC, 0x0803D9FE, 0x080977E5);
  m4aSongNumStart(22);

  TIME(0x0803DA02, 0x0803DA08, gUnknown_03005148 != 0 ? 0x0803DA0B : 0x0803DA3F, IW);
  if (gUnknown_03005148 != 0) {
    gStageCamera.minX = 0x422;
    gStageCamera.unk26 = (u16)gStageCamera.unk26 | 0x8000;
    gBgCntRegs[3] &= 0x3FFF;
    TIME(0x0803DA0A, 0x0803DA2C, gGameMode == 0 ? 0x0803DA2F : 0x0803DA3F, IW, IW, IW, IW, IW, IW);
    if (gGameMode == 0) {
      gStageFlags |= 4;
      gUnknown_03005034 = 18000;
      TIME(0x0803DA2E, 0x0803DA3C, 0x0803DA3F, IW, IW, IW);
    }
  }

  TIME(0x0803DA3E, 0x0803DA46, gUnknown_03005148 > 1 ? 0x0803DA49 : 0x0803DA7F, IW);
  if (gUnknown_03005148 > 1) {
    gStageCamera.maxY = 0x15C0;
    gStageCamera.unk26 = (u16)gStageCamera.unk26 | 0x8000;
    gBgCntRegs[3] &= 0x3FFF;
    TIME(0x0803DA48, 0x0803DA6C, gGameMode == 0 ? 0x0803DA6F : 0x0803DA7F, IW, IW, IW, IW, IW, IW);
    if (gGameMode == 0) {
      gStageFlags |= 4;
      gUnknown_03005034 = 18000;
      TIME(0x0803DA6E, 0x0803DA7C, 0x0803DA7F, IW, IW, IW);
    }
  }

  TIME(0x0803DA7E, 0x0803DA82, gUnknown_03005148 > 2 ? 0x0803DA85 : 0x0803DABF, IW);
  if (gUnknown_03005148 > 2) {
    gBgCntRegs[3] &= 0x3FFF;
    gStageCamera.unk26 |= 0x4000; gStageCamera.unk26 &= 0x7FFF;
    gStageCamera.maxY = 0xCC0;
    TIME(0x0803DA84, 0x0803DAAC, gGameMode == 0 ? 0x0803DAAF : 0x0803DABF, IW, IW, IW, IW, IW, IW);
    if (gGameMode == 0) {
      gStageFlags |= 4;
      gUnknown_03005034 = 18000;
      TIME(0x0803DAAE, 0x0803DABC, 0x0803DABF, IW, IW, IW);
    }
  }
  TIME(0x0803DABE, 0x0803DAC2, BACK);
}

/** StageInit_Zone6Act2, 0x0803DE94: Cosmic Angel Zone's own start: its eight background animations, and its song. */
void StageInit_Zone6Act2(void) {
  TIME(0x0803DE94, 0x0803DEA4, 0x0800CF05);
  sub_800CF04(0x2000, 0x33D, 0, NULL);
  TIME(0x0803DEA6, 0x0803DEB0, 0x0800CF05);
  sub_800CF04(0x2000, 0x33E, 0, NULL);
  TIME(0x0803DEB2, 0x0803DEBC, 0x0800CF05);
  sub_800CF04(0x2000, 0x33F, 0, NULL);
  TIME(0x0803DEBE, 0x0803DEC8, 0x0800CF05);
  sub_800CF04(0x2000, 0x352, 0, NULL);
  TIME(0x0803DECA, 0x0803DED4, 0x0800CF05);
  sub_800CF04(0x2000, 0x353, 0, NULL);
  TIME(0x0803DED6, 0x0803DEE2, 0x0800CF05);
  sub_800CF04(0x2000, 0x350, 0, NULL);
  TIME(0x0803DEE4, 0x0803DEEE, 0x0800CF05);
  sub_800CF04(0x2000, 0x34E, 0, NULL);
  TIME(0x0803DEF0, 0x0803DEFA, 0x0800CF05);
  sub_800CF04(0x2000, 0x34F, 0, NULL);
  TIME(0x0803DEFC, 0x0803DF00, 0x080977E5);
  m4aSongNumStart(23);
  TIME(0x0803DF02, 0x0803DF06, BACK);
}

/** StageInit_Zone7Act1, 0x0803DF24: X Zone's own start: its song. */
void StageInit_Zone7Act1(void) {
  TIME(0x0803DF24, 0x0803DF2A, 0x080977E5);
  m4aSongNumStart(24);
  TIME(0x0803DF2C, 0x0803DF2E, BACK);
}

/** StageSetTimeLimit, 0x0804CFF8: sets time-limit / demo mode configuration registers at 0x030060E0. */
void StageSetTimeLimit(u32 param0) {
  u16 *ptr = gUnknown_030060E0;

#ifndef MATCHING
  TIME(0x0804CFF8, 0x0804CFFE, param0 == 0 ? 0x0804D00Du : 0x0804D001u);
  if (param0 != 0) TIME(0x0804D000, 0x0804D00A, !(gStageFlags & 0x40) ? 0x0804D021u : 0x0804D00Du, IW);
  if (param0 == 0 || (gStageFlags & 0x40)) TIME(0x0804D00C, 0x0804D014, 0x0804D02Bu, IW, IW);
  else TIME(0x0804D020, 0x0804D022, param0 != 1 ? 0x0804D02Bu : 0x0804D025u);
  if (param0 == 1 && !(gStageFlags & 0x40)) TIME(0x0804D024, 0x0804D028, 0x0804D02Bu, IW, IW);
  TIME(0x0804D02A, 0x0804D02A, BACK);
#endif
  if (param0 == 0 || (gStageFlags & 0x40)) {
    ptr[0] = 1;
    ptr[1] = 2;
  } else if (param0 == 1) {
    ptr[0] = 2;
    ptr[1] = 1;
  }
}

/** ApplyGameStageSettingsAndStart, 0x0803DBA0: resets the rings and lives for a new stage, moves the difficulty aside
 *  where the mode plays without it, sets the time limit and starts the stage. */
void ApplyGameStageSettingsAndStart(void) {
#ifndef MATCHING
  TIME(0x0803DBA0, 0x0803DBBC, gGameMode <= 1 ? 0x0803DBC3u : 0x0803DBBFu, IW, IW, IW, IW, IW);
  if (gGameMode > 1) TIME(0x0803DBBE, 0x0803DBC0, 0x0803DBC3u, IW);
  TIME(0x0803DBC2, 0x0803DBCA, (u8)(gGameMode - 1) <= 2 ? 0x0803DBDBu : 0x0803DBCDu);
  if ((u8)(gGameMode - 1) > 2) TIME(0x0803DBCC, 0x0803DBD8, !(gStageFlags & 0x40) ? 0x0803DBE5u : 0x0803DBDBu, IW);
  if ((u8)(gGameMode - 1) <= 2 || (gStageFlags & 0x40)) TIME(0x0803DBDA, 0x0803DBE2, 0x0803DBE5u, IW, IW, IW);
#endif
  gUnknown_03005030 = 0;
  gUnknown_03005024 = 3;
  gUnknown_03005020 = gCurrentLevel;
  if (gGameMode > 1) {
    gUnknown_03005024 = 1;
  }
  if ((u8)(gGameMode - 1) <= 2 || (gStageFlags & 0x40)) {
    gUnknown_03005080 = gLoadedSaveGame.difficultyLevel;
    gLoadedSaveGame.difficultyLevel = 0;
  }
  TIME(0x0803DBE4, 0x0803DBE8, 0x0804CFF9u, IW);
  StageSetTimeLimit(gLoadedSaveGame.timeLimitDisabled);
  TIME(0x0803DBEA, 0x0803DBEC, 0x0803CE21u);
#ifndef MATCHING
  extern void sa_ach_act_start(void);
  sa_ach_act_start();
#endif
  CreateGameStage();
  TIME(0x0803DBEE, 0x0803DBF0, BACK);
}

/** CreateGameStage, 0x0803CE20: initializes stage player slots, stage timers, and launches the stage setup. */
void CreateGameStage(void) {
  gUnknown_0300501C = 0;
  gUnknown_03005148 = 0;
  gUnknown_03004FEC = 0;
  gUnknown_03005088 = 1;
  TIME(0x0803CE20, 0x0803CE3E, gGameMode > 1 ? 0x0803CE41 : 0x0803CE71, IW, IW, IW, IW, IW);

  if (gGameMode > 1) {
    TIME(0x0803CE40, 0x0803CE50, 0x0803CE87, IW, IW);
    TIME(0x0803CE86, 0x0803CE8C, 0x08046C85);
    InitPlayerWrapper(gSelectedCharacter, gCurrentLevel, 0, &gStagePlayer);
    TIME(0x0803CE8E, 0x0803CE8E, 0x0803CED5);
  } else if (gCurrentLevel == 13) {
    TIME(0x0803CE70, 0x0803CE78, 0x0803CE7B, IW);
    TIME(0x0803CE7A, 0x0803CE8C, 0x08046C85, IW, IW);
    InitPlayerWrapper(gSelectedCharacter, gCurrentLevel, 0, &gStagePlayer);
    TIME(0x0803CE8E, 0x0803CE8E, 0x0803CED5);
  } else {
    TIME(0x0803CE70, 0x0803CE78, 0x0803CE9D, IW);
    TIME(0x0803CE9C, 0x0803CEAC, 0x08046C85, IW, IW);
    InitPlayerWrapper(gSelectedCharacter, gCurrentLevel, 0, &gStagePlayer);
    TIME(0x0803CEAE, 0x0803CEB8, gStageTailsEnabled != 0 ? 0x0803CEBB : 0x0803CED5, IW);
#ifndef MATCHING
    if (gStageTailsEnabled != 0) TIME(0x0803CEBA, 0x0803CEC0, gSelectedCharacter == 0 ? 0x0803CEC3 : 0x0803CED5, IW);
#endif
    if (gStageTailsEnabled != 0 && gSelectedCharacter == 0) {
      gUnknown_03005088 = 2;
      TIME(0x0803CEC2, 0x0803CED2, 0x08046C85, IW, IW);
      InitPlayerWrapper(1, gCurrentLevel, 1, &gStagePartner);
    }
  }

  gUnknown_03005120 = 0;
  gStageFlags &= ~0x80;
  TIME(0x0803CED4, 0x0803CEEA, gGameMode > 1 ? 0x0803CEED : 0x0803CEF5, IW, IW, IW, IW);
  if (gGameMode > 1) {
    gUnknown_03005038 = gFrameCount;
    TIME(0x0803CEEC, 0x0803CEF2, 0x0803CEF5, IW, IW);
  }
  gUnknown_03004FE4 = 0;
  // the modes 6 and 4 are tested one after the other, so a 6 ends the run at the first test
#ifndef MATCHING
  if (gGameMode == 6) TIME(0x0803CEF4, 0x0803CEFC, 0x0803CF03, IW, IW);
  else TIME(0x0803CEF4, 0x0803CF00, gGameMode == 4 ? 0x0803CF03 : 0x0803CF41, IW, IW);
#endif

  if (gGameMode == 6 || gGameMode == 4) {
    gUnknown_03005034 = 0x2A30;
    TIME(0x0803CF02, 0x0803CF08, 0x0803CF59, IW);
    TIME(0x0803CF58, 0x0803CF5A, 0x0803CF69);
  } else if (gGameMode == 5) {
    gUnknown_03005034 = 0x4650;
    TIME(0x0803CF40, 0x0803CF4A, 0x0803CF59, IW);
    TIME(0x0803CF58, 0x0803CF5A, 0x0803CF69);
  } else {
    TIME(0x0803CF40, 0x0803CF42, 0x0803CF55);
    gUnknown_03005034 = 0;
    TIME(0x0803CF54, 0x0803CF5A, 0x0803CF69, IW);
  }

  StageInit();
  TIME(0x0803CF5C, 0x0803CF60, BACK);
}

/** sub_800CF04, 0x0800CF04: creates a one-shot background sprite animation task. */
struct Task *sub_800CF04(u16 priority, u16 anim, u8 variant, TaskDestructor dtor) {
#ifndef MATCHING
  TIME(0x0800CF04, 0x0800CF2A, 0x08001589);
#endif
  struct Task *t = TaskCreate(CODE(Task_800CF90), sizeof(struct Sprite), priority, 0, dtor);
  struct Sprite *s = TASK_DATA(t);

  s->x = 0;
  s->y = 0;
  s->graphics.dest = NULL;
  s->oamFlags = 0;
  s->graphics.size = 0;
  s->graphics.anim = anim;
  s->variant = variant;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0;
  TIME(0x0800CF2C, 0x0800CF7A, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  return t;
}

s32 UpdateSpriteAnimation_BG(struct Sprite *s);

/** Task_800CF90, 0x0800CF90: advances a background sprite animation and destroys its task when it ends. */
void Task_800CF90(void) {
  struct Sprite *s = TASK_DATA(gCurTask);
#ifndef MATCHING
  s32 animRes;
#endif

  TIME(0x0800CF90, 0x0800CFA0, 0x08002659, IW, IW);
#ifdef MATCHING
  if (UpdateSpriteAnimation_BG(s) == 0) {
    TaskDestroy(gCurTask);
  }
#else
  animRes = UpdateSpriteAnimation_BG(s);
  TIME(0x0800CFA2, 0x0800CFA4, animRes == 0 ? 0x0800CFA7 : 0x0800CFAD);
  if (animRes == 0) {
    TIME(0x0800CFA6, 0x0800CFAA, 0x08001621, IW);
    TaskDestroy(gCurTask);
  }
  TIME(0x0800CFAC, 0x0800CFB0, BACK);
#endif
}

/** Task_803F690, 0x0803F690: enables the stage display layers on the first camera frame and advances to the camera update task. */
void Task_803F690(void) {
  gDispCnt |= 0x1E00;
  if (gGameMode == 6) {
    gDispCnt &= ~0x2000;
  }
  gCurTask->main = CODE(Task_803F6CC);
}

// the Moon's own V-count interrupt in place of the game's
#define FLAGS_40 0x40
#define LEVEL_MOON 13
#define INTR_INDEX_VCOUNT 3

/** TaskDestructor_803F628, 0x0803F628: the camera's task gone, the backgrounds' scrolling is put back to none, the
 *  Moon's V-count interrupt gives way to the game's own, and the H-blank's copy stops. */
void TaskDestructor_803F628(struct Task *t) {
  s32 i;

  gStageCamera.movementTask = NULL;
  for (i = 0; i < 4; i++) {
    gBgScrollRegs[i][0] = 0;
    gBgScrollRegs[i][1] = 0;
#ifndef MATCHING
    if (i == 0) TIME(0x0803F628, 0x0803F644, 0x0803F63B, IW, IW, IW);
    else TIME(0x0803F63A, 0x0803F644, i < 3 ? 0x0803F63B : 0x0803F647, IW, IW);
#endif
  }

  TIME(0x0803F646, 0x0803F64C, gCurrentLevel == LEVEL_MOON ? 0x0803F64F : 0x0803F669, IW);
  if (gCurrentLevel == LEVEL_MOON) {
    TIME(0x0803F64E, 0x0803F656, (gFlags & FLAGS_40) ? 0x0803F659 : 0x0803F669, IW);
  }
  if (gCurrentLevel == LEVEL_MOON && (gFlags & FLAGS_40)) {
    gIntrTable[INTR_INDEX_VCOUNT] = gIntrTableTemplate[INTR_INDEX_VCOUNT];
    gFlags &= ~FLAGS_40;
    TIME(0x0803F658, 0x0803F666, 0x0803F669, ROM, IW, IW);
  }

  gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  TIME(0x0803F668, 0x0803F676, BACK, IW, IW);
}

/** sub_803CB18, 0x0803CB18: creates the stage palette/fade control task and clears its 5 state bytes. */
void sub_803CB18(void) {
  TIME(0x0803CB18, 0x0803CB2C, 0x08001589);
  TaskCreate(CODE(Task_StageMusicManager), 0, 0x4000, 0, NULL);
  gUnknown_03005040[0] = 0;
  gUnknown_03005040[1] = 0;
  gUnknown_03005040[2] = 0;
  gUnknown_03005040[3] = 0;
  gUnknown_03005040[4] = 0;
  TIME(0x0803CB2E, 0x0803CB40, BACK, IW, IW, IW, IW, IW);
}

// (for the console's time: the runs of memcpy, at 0x0809B2C4, which the original calls where the C copies a
// background: 64 bytes on whole words from the cartridge to the fast work memory, four rounds of four words, and no
// byte left over)
#ifdef MATCHING
#define TIME_MEMCPY_BACKGROUND()
#else
#define TIME_MEMCPY_BACKGROUND()                                                    \
  do {                                                                              \
    TIME(0x0809B2C4, 0x0809B2F2, 0x0809B2DF, ROM, IW, ROM, IW, ROM, IW, ROM, IW);   \
    TIME(0x0809B2DE, 0x0809B2F2, 0x0809B2DF, ROM, IW, ROM, IW, ROM, IW, ROM, IW);   \
    TIME(0x0809B2DE, 0x0809B2F2, 0x0809B2DF, ROM, IW, ROM, IW, ROM, IW, ROM, IW);   \
    TIME(0x0809B2DE, 0x0809B2F6, 0x0809B303, ROM, IW, ROM, IW, ROM, IW, ROM, IW);   \
    TIME(0x0809B302, 0x0809B30C, 0x0809B31F);                                       \
    TIME(0x0809B31E, 0x0809B320, BACK);                                             \
  } while (0)
#endif

/** InitCamera, 0x0803E0B0: sets up stage backgrounds, collision pointer, camera bounds, and stage background task. */
void InitCamera(u32 level) {
  struct StageCamera *cam = &gStageCamera;
  const s8 *dims = gUnknown_084A6BF0[level];

  gDispCnt = 0x3E40;
  TIME(0x0803E0B0, 0x0803E0D4, level == 13 ? 0x0803E0D7 : 0x0803E0DD, IW);
  if (level == 13) {
    gDispCnt = 0x3741;
    TIME(0x0803E0D6, 0x0803E0DA, 0x0803E0DD, IW);
  }

  gBgCntRegs[1] = 0x1E01;
  gBgCntRegs[2] = 0x1F02;

  {
    s32 size = (((dims[0] + 31) >> 6) | (((dims[1] + 31) >> 6) << 1)) << 14;
    s32 sb = (dims[3] << 8) | 3;
    gBgCntRegs[3] = size | sb | (dims[2] << 2);
  }
  TIME(0x0803E0DC, 0x0803E11C, level == 13 ? 0x0803E11F : 0x0803E14D, IW, IW, ROM, ROM, ROM, ROM, IW);

  if (level == 13) {
    s32 size, sb;
    gBgCntRegs[0] = 0x1F02;
    size = (((dims[0] + 31) >> 6) | (((dims[1] + 31) >> 6) << 1)) << 14;
    sb = (dims[3] << 8) | 3;
    gBgCntRegs[1] = size | sb | (dims[2] << 2);
    TIME(0x0803E11E, 0x0803E14A, 0x0803E14D, IW, ROM, ROM, ROM, ROM, IW);
  }

  {
    struct Background *bgs = gStageBackgrounds;

    TIME(0x0803E14C, 0x0803E15A, 0x0809B2C5);
    memcpy(&bgs[1], &gUnknown_084A6A60[0], sizeof(struct Background));
    TIME_MEMCPY_BACKGROUND();
    gStageBackgrounds[1].tilemapId = level * 3;
    TIME(0x0803E15C, 0x0803E172, 0x0809B2C5, IW);

    memcpy(&bgs[2], &gUnknown_084A6A60[1], sizeof(struct Background));
    TIME_MEMCPY_BACKGROUND();
    gStageBackgrounds[2].tilemapId = level * 3 + 1;
    TIME(0x0803E174, 0x0803E180, level == 13 ? 0x0803E183 : 0x0803E18F, IW);
    if (level == 13) {
      gStageBackgrounds[2].flags &= ~3;
      TIME(0x0803E182, 0x0803E18C, 0x0803E18F, IW, IW);
    }
    TIME(0x0803E18E, 0x0803E198, 0x0809B2C5);

    memcpy(&bgs[3], &gUnknown_084A6A60[2], sizeof(struct Background));
    TIME_MEMCPY_BACKGROUND();
    gStageBackgrounds[3].tilemapId = level * 3 + 2;
    gStageBackgrounds[3].graphics.dest = (void *)(VRAM + (dims[2] << 14));
    gStageBackgrounds[3].layoutVram = (u16 *)(VRAM + (dims[3] << 11));
    gStageBackgrounds[3].targetTilesX = dims[0];
    gStageBackgrounds[3].targetTilesY = dims[1];
    TIME(0x0803E19A, 0x0803E1DA, level == 13 ? 0x0803E1DD : 0x0803E1ED, IW, ROM, IW, ROM, IW, ROM, IW, ROM, IW);
    if (level == 13) {
      gStageBackgrounds[3].flags = (gStageBackgrounds[3].flags & ~3) | 1;
      TIME(0x0803E1DC, 0x0803E1EA, 0x0803E1ED, IW, IW);
    }

    gBgSprites_Unknown1[1] = 0;
    gBgSprites_Unknown2[1][0] = 0;
    gBgSprites_Unknown2[1][1] = 0;
    gBgSprites_Unknown2[1][2] = 0xFF;
    gBgSprites_Unknown2[1][3] = 0x20;

    gBgSprites_Unknown1[2] = 0;
    gBgSprites_Unknown2[2][0] = 0;
    gBgSprites_Unknown2[2][1] = 0;
    gBgSprites_Unknown2[2][2] = -1;
    gBgSprites_Unknown2[2][3] = 0x20;
    TIME(0x0803E1EC, level == 10 ? 0x0803E21A : 0x0803E214, level == 10 ? 0x080019C1 : 0x0803E25B, IW, IW, IW, IW,
         IW, IW, IW, IW, IW, IW);

    if (level == 10) {
      DrawBackground(&gStageBackgrounds[3]);
      DMA3_COPY16(gStageBackgrounds[3].layout, gStageBackgrounds[3].layoutVram, 0x1000);
      gBgCntRegs[3] &= ~0x1F00;
      gBgCntRegs[3] |= (dims[3] + 2) << 8;
      gStageBackgrounds[3].layoutVram = (u16 *)(VRAM + ((dims[3] + 2) << 11));
      gStageBackgrounds[3].unk20 = 0x40;
      // (the copy's source and destination are read from the background between the stores that start it)
      TIME(0x0803E21C, 0x0803E258, 0x0803E25B, IW, 0x040000D4u, IW, 0x040000D8u, 0x040000DCu, 0x040000DCu, IW, IW,
           ROM, IW, ROM, IW, IW);
    }

    TIME(0x0803E25A, 0x0803E260, gGameMode == 6 ? 0x0803E263 : 0x0803E27B, IW);
    if (gGameMode == 6) {
      gStageBackgrounds[1].flags |= 0x208;
      gStageBackgrounds[2].flags |= 0x208;
      TIME(0x0803E262, 0x0803E278, 0x0803E27B, IW, IW, IW, IW);
    }

    TIME(0x0803E27A, level == 13 ? 0x0803E284 : 0x0803E27E, level == 13 ? 0x080019C1 : 0x0803E2DD);
    if (level == 13) {
      DrawBackground(&gStageBackgrounds[2]);
      TIME(0x0803E286, 0x0803E28A, 0x080019C1);
      DrawBackground(&gStageBackgrounds[3]);
      TIME(0x0803E28C, 0x0803E28C, 0x0803E2EF);
    } else {
      TIME(0x0803E2DC, 0x0803E2E0, 0x080019C1);
      DrawBackground(&gStageBackgrounds[1]);
      TIME(0x0803E2E2, 0x0803E2E6, 0x080019C1);
      DrawBackground(&gStageBackgrounds[2]);
      TIME(0x0803E2E8, 0x0803E2EC, 0x080019C1);
      DrawBackground(&gStageBackgrounds[3]);
    }
  }

  if (gGameMode != 6) {
    gRefCollision = gUnknown_084A6DA4[level];
    TIME(0x0803E2EE, 0x0803E308, 0x0803E331, IW, ROM, IW);
  } else {
    TIME(0x0803E2EE, 0x0803E2F4, 0x0803E325, IW);
    gRefCollision = *(const struct Collision **)0x02033004;
    TIME(0x0803E324, 0x0803E32E, 0x0803E331, EW, IW);
  }

  cam->minY = 0;
  cam->maxY = gRefCollision->pxHeight;
  cam->minX = 0;
  cam->maxX = gRefCollision->pxWidth;
#ifndef MATCHING
  // no boss's arena, as an act starts (camera.js createCamera)
  // (declared where it's called, so the file's other twins are built as they were)
  void sa_wide_arena_none(void);
  void sa_ach_arena_clear(void);
  sa_wide_arena_none();
  sa_ach_arena_clear();
#endif

  cam->x = cam->unk8 = (gStagePlayer.x >> 8) - 120;
  cam->y = cam->unkA = (gStagePlayer.y >> 8) + cam->unk22 - 84;

  cam->shiftX = 16;
  cam->shiftY = 12;
  cam->unkC = 0;
  cam->unkE = 0;
  cam->unk10 = 0;
  cam->unk12 = 0;
  cam->unk1C = 0;
  cam->unk1E = 8;
  cam->unk20 = 0;
  cam->unk22 = 0;
  cam->unk26 = 0;
  cam->unk28 = 0;
  cam->unk2A = 0;
  cam->unk34 = 0;
  cam->unk36 = 0;
  cam->unk38 = gStagePlayer.unkF - 4;
  // (the stage's size is read from its collision, wherever that is kept)
  TIME(0x0803E330, 0x0803E396, 0x08001589, IW, IW, (u32)gRefCollision, IW, IW, (u32)gRefCollision, IW, IW, IW, IW,
       IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);

  cam->movementTask = TaskCreate(CODE(Task_803F690), 0, 0xF00, 0, CODE(TaskDestructor_803F628));
  cam->fn2C = gUnknown_084A6BA8[level];
  TIME(0x0803E398, gUnknown_084A6B60[level] != NULL ? 0x0803E3AE : 0x0803E3AA,
       gUnknown_084A6B60[level] != NULL ? 0x08099845 : 0x0803E3B1, IW, ROM, IW, ROM);
  if (gUnknown_084A6B60[level] != NULL) {
    TIME(0x08099844, 0x08099844, (u32)gUnknown_084A6B60[level]);
    CALL(gUnknown_084A6B60[level])();
  }
  TIME(0x0803E3B0, 0x0803E3BE, BACK);
}
