// A multiplayer game over one cartridge, once the others have booted what it sent: the nine parts of the ring game sent
// to them, a bar a part, until every console has them all, and what opens the round and its results.
#include "multiplayer_one_pak.h"
#include "multi_sio.h"
#include "sio32_multi_load.h"

void OnePakLoadStarts(void);
void OnePakLoadEnds(void);
void OnePakLinkAgain(void);
void OnePakLinkOpens(void);
void Task_OnePakLoads(void);
void OnePakResults(void);
void OnePakPacketsStart(void);
void OnePakLink(void);

#define NUM_PARTS 9
// what a console sends once it has every part
#define PACKET_LOADED 0x10
#define MAX_MISSING_HEARTBEATS 180
#define GAME_MODE_COLLECT_RINGS 6
#define SE_RETURN 107
#define ORANGE (31 | 19 << 5)
// where in the palette the bar is
#define BAR_COLORS (2 * 16)
// gMultiSioStatusFlags
#define SIO_LD_ENABLE 0x10
#define SIO_LD_REQUEST 0x20
#define SIO_LD_SUCCESS 0x40
#define SIO_CONNECTIONS() ((u32)(gMultiSioStatusFlags & 0xF00) >> 8)

/** How many rounds each player has won. */
extern u8 gUnknown_0300500C[MAX_PLAYERS];
/** The parts, 32 KB each. */
extern void *const gUnknown_080B8400[NUM_PARTS];

#define CPU_FILL16(value, dest, size)                               \
  {                                                                 \
    vu16 tmp = (vu16)(value);                                       \
    CpuSet((void *)&tmp, dest, CPU_SET_SRC_FIXED | ((size) / 2 & 0x1FFFFF)); \
  }

/** No characters, no rounds won, and the players in the order they are linked in. */
#define RESET_PLAYERS(i)                  \
  for (i = 0; i < MAX_PLAYERS; i++) {     \
    gMultiplayerCharacters[i] = 0;        \
    gUnknown_0300500C[i] = 0;             \
    gMultiplayerRanks[i] = i;             \
    gMultiplayerMissingHeartbeats[i] = 0; \
  }

/** OnePakLink, 0x0800F98C: the consoles on the link heard and told which part comes, with the bar as long as the parts
 *  sent: a console silent for too long ends the link, and one that has every part opens the results' screen. */
void OnePakLink(void) {
  u32 i;
  u8 length;
  u8 id;
  u32 connections;
  struct ModeSelect *select = TASK_DATA(gCurTask);

  if ((gMultiSioStatusFlags & SIO_LD_REQUEST) && select->unk204 < NUM_PARTS) {
    gCurTask->main = CODE(OnePakLoadStarts);
  }
  if (gMultiSioStatusFlags & SIO_LD_ENABLE) {
    select->unk202 = 1;
  }
  *(u8 *)&gSioSend = gLoadedSaveGame.uiLanguage;
  gMultiSioStatusFlags = MultiSioMain(&gSioSend, gMultiSioRecv, select->unk202);
  if (select->unk205 == 0) {
    MultiSioStart();
    select->unk205 = 1;
  }

  connections = SIO_CONNECTIONS();
  for (id = 1; id < MAX_PLAYERS; id++) {
    if (gMultiSioStatusFlags & (1 << (id + 8))) {
      if (!((1 << id) & gMultiSioStatusFlags)) {
        if (gMultiplayerMissingHeartbeats[id]++ > MAX_MISSING_HEARTBEATS) {
          LINK_ERROR_WITH_SOUND();
          return;
        }
      } else {
        gMultiplayerMissingHeartbeats[id] = 0;
      }
    }

    if (connections << id) {
      union SioPacket *recv = &gSioRecv[id];
      if (recv->menu.kind == PACKET_LOADED) {
#ifdef MATCHING
        // the same as below, with each pointer in the register the original has it in
        register struct Task **task asm("r8");
        register struct Task **from asm("r1");
        i = 0;
        task = &gCurTask;
        for (; i < MAX_PLAYERS; i++) {
          gMultiplayerCharacters[i] = 0;
          gUnknown_0300500C[i] = 0;
          gMultiplayerRanks[i] = i;
          gMultiplayerMissingHeartbeats[i] = 0;
        }
        from = task;
        (*from)->main = CODE(OnePakResults);
        gDispCnt = 0x40;
        asm("" : : "r"(from));
#else
        RESET_PLAYERS(i);
        gCurTask->main = CODE(OnePakResults);
        gDispCnt = 0x40;
#endif
        return;
      }
    }
  }

  gFlags |= 1;
  length = (select->unk204 * 16 + 8) / 9u;
  CPU_FILL16(0, &gBgPalette[BAR_COLORS + length], (16 - length) * 2);
  CPU_FILL16(ORANGE, &gBgPalette[BAR_COLORS], length * 2);
  if (select->unk204 != gSioRecv[0].menu.value) {
    select->unk204 = gSioRecv[0].menu.value;
    select->unk1F8 = 0;
  }
}

/** OnePakLoadStarts, 0x0800FBC8: the next part sent in the link's 32-bit mode, or, with none left, the results' screen
 *  over packets again. */
void OnePakLoadStarts(void) {
  u32 i;
  struct ModeSelect *select = TASK_DATA(gCurTask);

  MultiSioStop();
  if (select->unk204 == NUM_PARTS) {
    RESET_PLAYERS(i);
    gIntrTable[0] = (IntrFunc)select->unk1F0;
    gMultiSioEnabled = TRUE;
    MultiSioInit(SIO_CONNECTIONS());
    MultiSioStart();
    gCurTask->main = CODE(OnePakResults);
    gDispCnt = 0x40;
    return;
  }
  select->unk1F0 = (void *)gIntrTable[0];
  gIntrTable[0] = CODE(Sio32MultiLoadIntr);
  Sio32MultiLoadInit(gMultiSioStatusFlags & SIO_PARENT, gUnknown_080B8400[select->unk204]);
  gCurTask->main = CODE(Task_OnePakLoads);
}

/** OnePakStartRound, 0x0800FCCC: the ring game's round opened, over one cartridge, its player ready to run. */
void OnePakStartRound(void) {
  u8 i;

  gGameMode = GAME_MODE_COLLECT_RINGS;
  gRingsScatterTask = NULL;
  gDummyTask = NULL;
  gGameStageTask = NULL;
  gStagePlayer.spriteTask = NULL;
  gStagePartner.spriteTask = NULL;
  gStageCamera.movementTask = NULL;
  gUnknown_03005018 = 0;
  gGameMode = GAME_MODE_COLLECT_RINGS;
  gEntitiesManagerTask = NULL;

  for (i = 0; i < MAX_PLAYERS; i++) {
    gMultiplayerPlayerTasks[i] = NULL;
  }

  ApplyGameStageSettingsAndStart();
  gStageFlags &= ~1;
  gStagePlayer.moveState &= ~0x200000;
  gStagePlayer.unk38 |= gUnknown_030060E0[0] | gUnknown_030060E0[1];
}

/** OnePakLinkOpens, 0x0800FF08: every console heard, and the link's packets started. */
void OnePakLinkOpens(void) {
  gMultiplayerMissingHeartbeats[3] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[0] = 0;
  OnePakPacketsStart();
  gCurTask->main = CODE(OnePakLink);
  MultiSioStart();
}

/** OnePakLinkAgain, 0x0800FF38: the same after a part. */
void OnePakLinkAgain(void) {
  gMultiplayerMissingHeartbeats[3] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[0] = 0;
  OnePakPacketsStart();
  gCurTask->main = CODE(OnePakLoadEnds);
}

/** OnePakPacketsStart, 0x0800FF64: the link as packets need it, with their interrupt. */
void OnePakPacketsStart(void) {
  struct ModeSelect *select = TASK_DATA(gCurTask);

  gIntrTable[0] = (IntrFunc)gMultiSioIntrFuncBuf;
  MultiSioInit(SIO_CONNECTIONS());
  select->unk202 = 0;
  select->unk205 = 0;
  gMultiSioStatusFlags = 0;
}

/** OnePakLoadEnds, 0x0800FFB0: the next part's number told to the others, once they say they have this one. */
void OnePakLoadEnds(void) {
  if (gMultiSioStatusFlags & SIO_LD_ENABLE) {
    if (gMultiSioStatusFlags & SIO_LD_SUCCESS) {
      gSioSend.menu.value++;
    }
    gCurTask->main = CODE(OnePakLink);
  }
  OnePakLink();
}

/** Task_OnePakLoads, 0x0800FFF0: a part being sent. */
void Task_OnePakLoads(void) {
  u32 progress = 0;

  if (Sio32MultiLoadMain(&progress)) {
    gCurTask->main = CODE(OnePakLinkAgain);
  }
}

/** OnePakResults, 0x08010018: the results' screen, where the first round is opened from. */
void OnePakResults(void) {
  TaskDestroy(gCurTask);
  CreateMultiplayerSinglePakResultsScreen(0);
}

/** OnePakGoBack, 0x08010030: B goes back to the two kinds of game. */
void OnePakGoBack(void) {
  if (gPressedKeys & B_BUTTON) {
    m4aSongNumStart(SE_RETURN);
    gCurTask->main = CODE(Task_800E648);
    gBgSprites_Unknown1[0] = 0;
    gBgSprites_Unknown2[0][0] = 0;
    gBgSprites_Unknown2[0][1] = 0;
    gBgSprites_Unknown2[0][2] = -1;
    gBgSprites_Unknown2[0][3] = 32;
  }
}
