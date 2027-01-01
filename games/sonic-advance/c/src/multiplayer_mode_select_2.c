// The multiplayer mode select's fade in, and the save's list of the players met, with the latest first.
#include "multiplayer_mode_select.h"
#include "core.h"
#include "save.h"
#include "task.h"
#include "time.h"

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

  TIME(0x0800FD6C, 0x0800FD8A, 0x0800FD8Du);
  for (i = 0; i < NUM_MULTIPLAYER_SCORES; i++) {
    same = TRUE;
    from = (u8 *)&packet->playerId;
    to = (u8 *)&gLoadedSaveGame.multiplayerScores[i];
    for (j = 0; j < 12; j++) {
#ifndef MATCHING
      if (j == 0) TIME(0x0800FD8C, 0x0800FD9C, from[0] == to[0] ? 0x0800FDA9u : 0x0800FD9Fu, IW, IW);
      else TIME(0x0800FDAE, 0x0800FDB8, from[j] == to[j] ? 0x0800FDA9u : 0x0800FDBBu, IW, IW);
#endif
      if (from[j] != to[j]) {
        same = FALSE;
#ifndef MATCHING
        if (j == 0) TIME(0x0800FD9E, 0x0800FDA0, 0x0800FE09u);
        else TIME(0x0800FDBA, 0x0800FDBA, 0x0800FDBDu);
#endif
        break;
      }
      TIME(0x0800FDA8, 0x0800FDAC, j + 1 > 11 ? 0x0800FDBDu : 0x0800FDAFu);
    }

#ifndef MATCHING
    if (same || j != 0) TIME(0x0800FDBC, 0x0800FDBE, !same ? 0x0800FE09u : 0x0800FDC1u);
#endif
    if (same) {
#ifndef MATCHING
      TIME(0x0800FDC0, 0x0800FDD0, i == 0 ? 0x0800FDF3u : 0x0800FDD3u, IW, IW, IW, IW, IW, IW, IW, IW);
      if (i != 0) TIME(0x0800FDD2, 0x0800FDD6, 0x0800FDD9u);
#endif
      found = gLoadedSaveGame.multiplayerScores[i];
      while (i > 0) {
        gLoadedSaveGame.multiplayerScores[i] = gLoadedSaveGame.multiplayerScores[i - 1];
        i--;
        TIME(0x0800FDD8, 0x0800FDF0, i != 0 ? 0x0800FDD9u : 0x0800FDF3u, IW, IW, IW, IW, IW, IW, IW, IW);
      }
      gLoadedSaveGame.multiplayerScores[0] = found;
      TIME(0x0800FDF2, 0x0800FDFE, 0x0800FE65u, IW, IW, IW, IW, IW, IW, IW, IW);
      TIME(0x0800FE64, 0x0800FE72, BACK);
      return;
    }
    TIME(0x0800FE08, 0x0800FE16, i + 1 < NUM_MULTIPLAYER_SCORES ? 0x0800FD8Du : 0x0800FE19u);
  }

  TIME(0x0800FE18, 0x0800FE1E, 0x0800FE21u);
  for (i = NUM_MULTIPLAYER_SCORES - 1; i > 0; i--) {
    gLoadedSaveGame.multiplayerScores[i] = gLoadedSaveGame.multiplayerScores[i - 1];
    TIME(0x0800FE20, 0x0800FE38, i - 1 != 0 ? 0x0800FE21u : 0x0800FE3Bu, IW, IW, IW, IW, IW, IW, IW, IW);
  }

  from = (u8 *)&packet->playerId;
  to = (u8 *)&gLoadedSaveGame.multiplayerScores[0];
  TIME(0x0800FE3A, 0x0800FE3C, 0x0800FE3Fu);
  for (i = 0; i < 12; i++) {
    *to++ = *from++;
    TIME(0x0800FE3E, 0x0800FE4A, i + 1 < 12 ? 0x0800FE3Fu : 0x0800FE4Du, IW, IW);
  }
  gLoadedSaveGame.multiplayerScores[0].wins = 0;
  gLoadedSaveGame.multiplayerScores[0].losses = 0;
  gLoadedSaveGame.multiplayerScores[0].draws = 0;
  TIME(0x0800FE4C, 0x0800FE62, 0x0800FE65u, IW, IW, IW);
}

/** Task_MultiplayerModeSelectScreenInit, 0x0800FEC4: the mode select fading in, until it takes keys. */
void Task_MultiplayerModeSelectScreenInit(void) {
  struct ModeSelect *select = TASK_DATA(gCurTask);

  select->qFade -= 0x80;
  TIME(0x0800FEC4, 0x0800FEDA, select->qFade > 0 ? 0x0800FEE5u : 0x0800FEDDu, IW, IW, IW, IW);
  if (select->qFade <= 0) {
    TIME(0x0800FEDC, 0x0800FEE2, 0x0800FEE5u, IW, IW);
    select->qFade = 0;
    gCurTask->main = CODE(Task_800E648);
  }

  gBldRegs.bldY = select->qFade >> 8;
  TIME(0x0800FEE4, 0x0800FEF0, 0x0800E799u, IW, IW);
  sub_800E798();
  TIME(0x0800FEF2, 0x0800FEF4, BACK);
}
