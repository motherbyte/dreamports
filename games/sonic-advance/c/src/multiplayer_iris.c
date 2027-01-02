// A round light in the middle of the screen with all around it darker, which comes on slowly, stays for ten seconds or
// until this console's player has a place in the round, and goes.
#include "core.h"
#include "multiplayer.h"
#include "stage.h"
#include "stage_init.h"
#include "task.h"
#include "time.h"

struct Task *sub_801C704(void);
void Task_801C770(void);
void Task_801C810(void);
void Task_801C8D4(void);
void sub_801C9AC(void);
void sub_801C9C0(u8 vcount);
void TaskDestructor_801C980(struct Task *t);

// where the console's place on the link is read
#define SIOCNT_AT 0x04000128u
#define WIN0H_AT 0x04000040u

#define REG_WIN0H 0x40
#define DISPCNT_WIN0_ON 0x2000
#define FULL_DARK 0x1000
#define DARK_STEP 64
#define LIGHT_FRAMES 600

/** The light's task: how dark the rest is, and the frames left. */
struct Iris {
  /* 0x00 */ u16 unk0;
  /* 0x02 */ s16 qDark;
  /* 0x04 */ u16 framesLeft;
  /* 0x06 */ u8 unk6;
};

/** Each line's window: where the light starts and ends. */
extern const u16 gUnknown_087BA034[160];

/** The window's edges set for the first line at the V-blank, and for each line after it. */
#define DRAW_LIGHT()                                               \
  gVBlankCallbacks[gNumVBlankCallbacks++] = CODE(sub_801C9AC);     \
  gFlags |= FLAGS_EXECUTE_VBLANK_CALLBACKS;                        \
  gHBlankCallbacks[gNumHBlankCallbacks++] = CODE(sub_801C9C0);     \
  gFlags |= FLAGS_EXECUTE_HBLANK_CALLBACKS

/** sub_801C704, 0x0801C6D4: the light's task, all of the screen as bright as ever. */
struct Task *sub_801C704(void) {
#ifndef MATCHING
  TIME(0x0801C6D4, 0x0801C6E8, 0x08001589u);
#endif
  struct Task *t = TaskCreate(CODE(Task_801C770), sizeof(struct Iris), 0x2000, 0, CODE(TaskDestructor_801C980));
  struct Iris *iris = TASK_DATA(t);

  iris->qDark = 0;
  iris->framesLeft = LIGHT_FRAMES;
  iris->unk6 = 0;
  iris->unk0 = 64;

  gDispCnt |= DISPCNT_WIN0_ON;
  gWinRegs[4] = 0x1F;
  gWinRegs[5] = 0x3F;
  gBldRegs.bldCnt = 0x3FDF;
  gBldRegs.bldY = 0;
  TIME(0x0801C6EC, 0x0801C726, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);

  return t;
}

/** Task_801C770, 0x0801C740: the rest of the screen going dark. */
void Task_801C770(void) {
  struct Iris *iris = TASK_DATA(gCurTask);

  iris->qDark += DARK_STEP;
  TIME(0x0801C740, 0x0801C75C, iris->qDark == FULL_DARK ? 0x0801C75Fu : 0x0801C763u, IW, IW, IW, IW);
  if (iris->qDark == FULL_DARK) {
    gCurTask->main = CODE(Task_801C810);
    TIME(0x0801C75E, 0x0801C760, 0x0801C763u, IW);
  }

  gBldRegs.bldY = iris->qDark >> 8;
  gWinRegs[2] = 17 << 8 | (160 - 16);
  DRAW_LIGHT();
  TIME(0x0801C762, 0x0801C7AC, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

// this console's place on the link, as the function below reads it
#ifdef MATCHING
#define HERE ((*control << 26) >> 30)
#else
#define HERE SIO_ID()
#endif

/** Task_801C810, 0x0801C7E0: the light on, for as long as it stays. */
void Task_801C810(void) {
  struct Iris *iris = TASK_DATA(gCurTask);
#ifdef MATCHING
  // read once more than it's used, and through a pointer, as the original does
  vu32 *control = (vu32 *)(0x04000000 + REG_SIOCNT);
  *control;
#endif

  gBldRegs.bldY = iris->qDark >> 8;
  DRAW_LIGHT();

  if (--iris->framesLeft == 0) {
    TIME(0x0801C7E0, 0x0801C844, 0x0801C847u, IW, IW, SIOCNT_AT, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    gCurTask->main = CODE(Task_801C8D4);
    TIME(0x0801C846, 0x0801C848, 0x0801C84Bu, IW);
  }
#ifndef MATCHING
  else TIME(0x0801C7E0, 0x0801C844, 0x0801C84Bu, IW, IW, SIOCNT_AT, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
#endif

  if ((s8)gMultiplayerRanks[HERE] != -1) {
    TIME(0x0801C84A, 0x0801C860, 0x0801C863u, SIOCNT_AT, IW);
    TIME(0x0801C862, 0x0801C866, 0x08001621u, IW);
    TaskDestroy(gCurTask);
  }
#ifndef MATCHING
  else TIME(0x0801C84A, 0x0801C860, 0x0801C86Bu, SIOCNT_AT, IW);
#endif
  TIME(0x0801C86A, 0x0801C872, BACK);
}

/** Task_801C8D4, 0x0801C8A4: the rest of the screen as bright as before, and the light gone. */
void Task_801C8D4(void) {
  struct Iris *iris = TASK_DATA(gCurTask);

  iris->qDark -= DARK_STEP;
  TIME(0x0801C8A4, 0x0801C8BC, iris->qDark < 0 ? 0x0801C8D7u : 0x0801C8BFu, IW, IW, IW, IW);
#ifndef MATCHING
  if (iris->qDark >= 0) {
    TIME(0x0801C8BE, 0x0801C8D4, (s8)gMultiplayerRanks[SIO_ID()] != -1 ? 0x0801C8D7u : 0x0801C8EDu, SIOCNT_AT, IW);
  }
#endif
  if (iris->qDark < 0 || (s8)gMultiplayerRanks[SIO_ID()] != -1) {
    TIME(0x0801C8D6, 0x0801C8D8, 0x08001621u);
    TaskDestroy(gCurTask);
    TIME(0x0801C8DC, 0x0801C8DC, 0x0801C929u);
    TIME(0x0801C928, 0x0801C92C, BACK);
    return;
  }

  gBldRegs.bldY = iris->qDark >> 8;
  DRAW_LIGHT();
  TIME(0x0801C8EC, 0x0801C92C, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** TaskDestructor_801C980, 0x0801C950: the window and the dark given back. */
void TaskDestructor_801C980(struct Task *t) {
  gDispCnt &= ~DISPCNT_WIN0_ON;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;
  gWinRegs[0] = 0;
  gWinRegs[2] = 0;
  TIME(0x0801C950, 0x0801C968, BACK, IW, IW, IW, IW, IW, IW);
}

/** sub_801C9AC, 0x0801C97C: the first line's window. */
void sub_801C9AC(void) {
  REG_WRITE16(REG_WIN0H, gUnknown_087BA034[0]);
  TIME(0x0801C97C, 0x0801C984, BACK, ROM, WIN0H_AT);
}

/** sub_801C9C0, 0x0801C990: the window of the line that starts. */
void sub_801C9C0(u8 vcount) {
#ifdef MATCHING
  vu16 *window = (vu16 *)(0x04000000 + REG_WIN0H);
  u32 at = vcount * 2;
  *window = *(const u16 *)(at + (u32)gUnknown_087BA034);
#else
  REG_WRITE16(REG_WIN0H, gUnknown_087BA034[vcount]);
#endif
  TIME(0x0801C990, 0x0801C99E, BACK, ROM, WIN0H_AT);
}
