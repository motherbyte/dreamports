// The multiplayer mode select's fade in, and the save's list of the players met, with the latest first.
#include "multiplayer_mode_select.h"
#include "core.h"
#include "save.h"
#include "task.h"

#define NUM_MULTIPLAYER_SCORES 10

/** 0x0800FD6C, sub_800FD9C: another console's player in the save's list of those met: moved to its top with their
 *  results if they are in it, or put there with none, the last one out. */
void sub_800FD9C(struct SioIdPacket *packet) {
  struct MultiplayerScore found;
  u32 i;
  u32 j;
  bool32 same;
  u8 *from;
  u8 *to;

  for (i = 0; i < NUM_MULTIPLAYER_SCORES; i++) {
    same = TRUE;
    from = (u8 *)&packet->playerId;
    to = (u8 *)&gLoadedSaveGame.multiplayerScores[i];
    for (j = 0; j < 12; j++) {
      if (from[j] != to[j]) {
        same = FALSE;
        break;
      }
    }

    if (same) {
      found = gLoadedSaveGame.multiplayerScores[i];
      while (i > 0) {
        gLoadedSaveGame.multiplayerScores[i] = gLoadedSaveGame.multiplayerScores[i - 1];
        i--;
      }
      gLoadedSaveGame.multiplayerScores[0] = found;
      return;
    }
  }

  for (i = NUM_MULTIPLAYER_SCORES - 1; i > 0; i--) {
    gLoadedSaveGame.multiplayerScores[i] = gLoadedSaveGame.multiplayerScores[i - 1];
  }

  from = (u8 *)&packet->playerId;
  to = (u8 *)&gLoadedSaveGame.multiplayerScores[0];
  for (i = 0; i < 12; i++) {
    *to++ = *from++;
  }
  gLoadedSaveGame.multiplayerScores[0].wins = 0;
  gLoadedSaveGame.multiplayerScores[0].losses = 0;
  gLoadedSaveGame.multiplayerScores[0].draws = 0;
}

/** Task_MultiplayerModeSelectScreenInit, 0x0800FEC4: the mode select fading in, until it takes keys. */
void Task_MultiplayerModeSelectScreenInit(void) {
  struct ModeSelect *select = TASK_DATA(gCurTask);

  select->qFade -= 0x80;
  if (select->qFade <= 0) {
    select->qFade = 0;
    gCurTask->main = CODE(Task_800E648);
  }

  gBldRegs.bldY = select->qFade >> 8;
  sub_800E798();
}
