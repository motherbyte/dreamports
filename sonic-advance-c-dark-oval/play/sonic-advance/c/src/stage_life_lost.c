// What follows a life lost in an act: the act again, Time Attack's lobby, or the game over. And Casino Paradise act
// 2's own start.
#include "core.h"
#include "stage.h"
#include "stage_init.h"
#include "save.h"
#include "task.h"
#include "stage_life_lost.h"

void CreateTimeAttackLobbyScreen(void);
void CreateGameOverScreen(u8 cause);
void CreateTimeOver(void);

// the player's lives, and the times the game can still be continued
#define gNumLives gUnknown_03005024
#define gContinues gUnknown_03005018
#define GAME_MODE_TIME_ATTACK 1
// the stage's flags: the act not yet under way, and the pause menu kept shut
#define STAGE_FLAG_ACT_START 0x1
#define STAGE_FLAG_DISABLE_PAUSE_MENU 0x20
// why the game is over: no lives left with a continue to spend, or with none
#define OVER_CAUSE_ZERO_LIVES 1
#define OVER_CAUSE_TIME_UP 2
// Casino Paradise act 2's song
#define MUS_CASINO_PARADISE_ACT_2 17

/** Every task goes, and the backgrounds and pictures waiting to be copied are dropped. */
#define LEAVE_THE_ACT()                                         \
  {                                                             \
    TasksDestroyInPriorityRange(0, 0xFFFF);                     \
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;   \
    gBgSpritesCount = 0;                                        \
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;      \
  }

/** HandleLifeLost, 0x0803D55C: a life lost, with the pause menu kept shut. Time Attack goes back to its lobby. Alone,
 *  the last life gone ends the game, taking a continue when there is one. Otherwise the act starts again. */
void HandleLifeLost(void) {
  gStageFlags |= STAGE_FLAG_DISABLE_PAUSE_MENU;

  if (gGameMode == GAME_MODE_TIME_ATTACK) {
    LEAVE_THE_ACT();
    CreateTimeAttackLobbyScreen();
    return;
  } else {
    if (gGameMode <= 1 && (--gNumLives == 0)) {
      gStageFlags |= STAGE_FLAG_ACT_START;
#ifndef MATCHING
      {
        extern void sa_ach_life_lost(int restarted);
        sa_ach_life_lost(0);
      }
#endif

      if ((s8)gContinues > 0) {
        gContinues--;
        CreateGameOverScreen(OVER_CAUSE_ZERO_LIVES);
      } else {
        CreateGameOverScreen(OVER_CAUSE_TIME_UP);
      }
    } else {
#ifndef MATCHING
      {
        extern void sa_ach_life_lost(int restarted);
        sa_ach_life_lost(1);
      }
#endif
      LEAVE_THE_ACT();
      StageInit();
    }
  }
}

/** HandleDeath, 0x0803D638: a life lost to the act's time, with the pause menu kept shut. Time Attack goes back to its
 *  lobby. The last life gone ends the game, taking a continue when there is one and keeping the best score when there
 *  isn't. Otherwise it's TIME OVER. */
void HandleDeath(void) {
  gStageFlags |= STAGE_FLAG_DISABLE_PAUSE_MENU;

  if (gGameMode == GAME_MODE_TIME_ATTACK) {
    LEAVE_THE_ACT();
    CreateTimeAttackLobbyScreen();
  } else if (--gNumLives == 0) {
#ifndef MATCHING
    {
      extern void sa_ach_life_lost(int restarted);
      sa_ach_life_lost(0);
    }
#endif
    if ((s8)gContinues > 0) {
      gContinues--;
      CreateGameOverScreen(OVER_CAUSE_ZERO_LIVES);
    } else {
      gLoadedSaveGame.unk420 =
        gUnknown_03005030 < gLoadedSaveGame.unk420 ? gLoadedSaveGame.unk420 : gUnknown_03005030;
      CreateGameOverScreen(OVER_CAUSE_TIME_UP);
    }
  } else {
#ifndef MATCHING
    {
      extern void sa_ach_life_lost(int restarted);
      sa_ach_life_lost(0);
    }
#endif
    CreateTimeOver();
  }
}

/** StageInit_Zone3Act2, 0x0803D90C: Casino Paradise act 2's own start: its eleven background animations, one of them
 *  twice, and its song. */
void StageInit_Zone3Act2(void) {
  sub_800CF04(0x2000, 0x330, 0, NULL);
  sub_800CF04(0x2000, 0x331, 0, NULL);
  sub_800CF04(0x2000, 0x332, 0, NULL);
  sub_800CF04(0x2000, 0x338, 0, NULL);
  sub_800CF04(0x2000, 0x339, 0, NULL);
  sub_800CF04(0x2000, 0x33B, 0, NULL);
  sub_800CF04(0x2000, 0x33B, 0, NULL);
  sub_800CF04(0x2000, 0x33C, 0, NULL);
  sub_800CF04(0x2000, 0x34B, 0, NULL);
  sub_800CF04(0x2000, 0x34C, 0, NULL);
  sub_800CF04(0x2000, 0x33A, 0, NULL);

  m4aSongNumStart(MUS_CASINO_PARADISE_ACT_2);
}
