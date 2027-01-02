// The step from an act's results to the next act: everything of the act goes, the save is written with the sound and
// the interrupts held meanwhile, and the next act starts, or in Time Attack its lobby.
#include "core.h"
#include "time.h"
#include "save.h"
#include "stage.h"
#include "stage_init.h"
#include "task.h"
#include "dma.h"
#include "screen.h"

void m4aSoundVSyncOn(void);
void CreateTimeAttackLobbyScreen(void);

// the acts there are, the Moon's the last
#define NUM_LEVEL_IDS 18
#define GAME_MODE_TIME_ATTACK 1

/** GoToNextLevel, 0x0803D6F0: every task, background and picture waiting goes, the save is written with the sound
 *  stopped and the interrupts held, and then the next act starts, after the last none, or Time Attack's lobby. */
void GoToNextLevel(void) {
  // each held as a word, as the compiler holds them, which its debugging records then place
  u32 irqEnable, irqMasterEnable, dispStat;

  TIME(0x0803D6F0, 0x0803D700, 0x08001955);
  TasksDestroyInPriorityRange(0, 0xFFFF);
  TIME(0x0803D702, 0x0803D71A, 0x08097919, IW, IW, IW, IW, IW);
  gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
  gBgSpritesCount = 0;
  gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
  m4aMPlayAllStop();
  TIME(0x0803D71C, 0x0803D71E, 0x08097DE9);
  m4aSoundVSyncOff();

  gFlags |= FLAGS_8000;
  irqEnable = REG_READ16(REG_IE);
  irqMasterEnable = REG_READ16(REG_IME);
  // (for the console's time: the instructions before DISPSTAT's read, whose H-blank bit the time decides)
  TIME(0x0803D720, 0x0803D738, 0x0803D73B, IW, 0x04000200, 0x04000208);
  dispStat = REG_READ16(REG_DISPSTAT);
  REG_WRITE16(REG_IE, 0);
  REG_READ16(REG_IE);
  REG_WRITE16(REG_IME, 0);
  REG_READ16(REG_IME);
  REG_WRITE16(REG_DISPSTAT, 0);
  REG_READ16(REG_DISPSTAT);
  {
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    DMA_SLOW_STOP(0);
    DMA_SLOW_STOP(1);
    DMA_SLOW_STOP(2);
    DMA_SLOW_STOP(3);
    TIME(0x0803D73A, 0x0803D7B8, 0x08012D4D, 0x04000004, 0x04000200, 0x04000200, 0x04000208,
         0x04000208, 0x04000004, 0x04000004, IW, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA,
         0x040000BA, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000D2,
         0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000DE, 0x040000DE, 0x040000DE,
         0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE);
    WriteSaveGame();
  }
  // (written before their stores are timed, which take them as they run)
  REG_WRITE16(REG_IE, irqEnable);
  REG_READ16(REG_IE);
  REG_WRITE16(REG_IME, irqMasterEnable);
  REG_READ16(REG_IME);
  REG_WRITE16(REG_DISPSTAT, dispStat);
  REG_READ16(REG_DISPSTAT);
  TIME(0x0803D7BA, 0x0803D7CE, 0x08097E65, 0x04000200, 0x04000200, 0x04000208, 0x04000208, 0x04000004, 0x04000004);
  m4aSoundVSyncOn();
  gFlags &= ~FLAGS_8000;

  if (gGameMode != GAME_MODE_TIME_ATTACK) {
    if (++gCurrentLevel < NUM_LEVEL_IDS) {
      TIME(0x0803D7D0, 0x0803D7F6, 0x0803CE21, IW, IW, IW, IW, IW);
#ifndef MATCHING
      extern void sa_ach_act_start(void);
      sa_ach_act_start();
#endif
      CreateGameStage();
      TIME(0x0803D7F8, 0x0803D7F8, 0x0803D845);
    } else {
      TIME(0x0803D7D0, 0x0803D7F2, 0x0803D845, IW, IW, IW, IW, IW);
    }
  } else {
    TIME(0x0803D7D0, 0x0803D7E2, 0x0803D841, IW, IW, IW);
    TIME(0x0803D840, 0x0803D842, 0x0806A171);
    CreateTimeAttackLobbyScreen();
  }
  TIME(0x0803D844, 0x0803D850, BACK);
}
