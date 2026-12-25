// The end of a round of a multiplayer game: each player's place worked out and shown, then the screen fades to white
// and the results open.
#include "core.h"
#include "dma.h"
#include "save.h"
#include "stage.h"
#include "stage_init.h"
#include "multiplayer.h"
#include "task.h"

struct MP2KPlayerState;

#ifdef MATCHING
void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);
#else
void *memcpy(void *dest, const void *src, unsigned long n);
void *memset(void *dest, int c, unsigned long n);
#endif

void CreateMultiplayerFinishHandler(void);
void Task_RoundOver(void);
void Task_TransitionToResultsScreen(void);
void CreateMultiplayerFinishResult(u8 sioId, u8 count);
void CreateMultiplayerResultsScreen(u8 mode);
void CreateMultiplayerSinglePakResultsScreen(u32 mode);
void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed);

extern struct MP2KPlayerState gMPlayInfo_BGM;
extern struct MP2KPlayerState gMPlayInfo_SE1;
extern struct MP2KPlayerState gMPlayInfo_SE2;
extern struct MP2KPlayerState gMPlayInfo_SE3;

#define SONG_ROUND_OVER 304
#define GAME_MODE_MULTI_PLAYER 3
#define GAME_MODE_CHAO_HUNT 4
#define GAME_MODE_TEAM_PLAY 5
#define GAME_MODE_COLLECT_RINGS 6
#define MAX_COURSE_TIME 36000
#define STAGE_FLAG_TIMER_REVERSED 0x4
#define RANK_NONE -1
#define RANK_FIRST 0
#define RANK_LOST 1
#define RANK_DRAW 4
#define RANK_TIME_OVER 5
#define BLEND_ALL_TO_WHITE 0xBF

#define gRingCount gUnknown_03004FEC
#define gCourseTime gUnknown_03005034
// the rings or Chao each player holds
#define gMultiplayerCharRings gUnknown_03004FE8
// the rounds of collecting rings each player has won
#define gMPRingCollectWins gUnknown_0300500C
#define TEAM_OF(id) ((gMultiplayerConnections & (0x10 << (id))) >> ((id) + 4))
#define XOR_SWAP(a, b) \
  {                    \
    (a) ^= (b);        \
    (b) ^= (a);        \
    (a) ^= (b);        \
  }

// four bytes copied as the word they are
#ifdef MATCHING
#define COPY_FOUR(dest, src) (*(u32 *)(dest) = *(u32 *)(src))
#else
#define COPY_FOUR(dest, src) memcpy(dest, src, 4)
#endif

/** The end of the round's task: the frames it has waited, then how far the fade is. */
struct RoundOver {
  /* 0x00 */ u16 timer;
  /* 0x02 */ u16 pad2;
};

/** The four players' numbers, in order. */
extern const u8 gUnknown_080B8498[MAX_PLAYERS];
/** The next place for what this console tells the others, and the next to send. */
extern u8 gUnknown_03005014;
extern u8 gUnknown_03005000;
extern u8 gUnknown_0300500C[MAX_PLAYERS];

/** CreateMultiplayerFinishHandler, 0x08019D6C: the round over: its song, its task, and each player's place with the
 *  word over them. In a Chao Hunt the most Chao win, for a player or a team, and an equal count is a draw. In a race
 *  it's only for those still running as time runs out. */
void CreateMultiplayerFinishHandler(void) {
  u8 order[MAX_PLAYERS];
  u8 counts[MAX_PLAYERS];
  struct Task *t;
  struct RoundOver *over;
  u32 i;
  u32 j;
  u32 finished;
  u8 result;

  memcpy(order, gUnknown_080B8498, MAX_PLAYERS);
  memset(counts, 0, MAX_PLAYERS);

  t = TaskCreate(CODE(Task_RoundOver), sizeof(struct RoundOver), 0x2000, 0, NULL);
  over = TASK_DATA(t);
  over->timer = 0;

  if (gGameMode != GAME_MODE_COLLECT_RINGS) {
    gUnknown_03005040[0] = 0xFF;
    m4aSongNumStart(SONG_ROUND_OVER);
  }

  if (gGameMode == GAME_MODE_CHAO_HUNT) {
    COPY_FOUR(counts, gMultiplayerCharRings);

    for (i = 0; i < MAX_PLAYERS; i++) {
      u32 j;

      for (j = 0; j < MAX_PLAYERS - 1 - i; j++) {
        if (counts[j] < counts[j + 1]) {
          XOR_SWAP(counts[j], counts[j + 1]);
          XOR_SWAP(order[j], order[j + 1]);
        }
      }
    }

    for (i = 0; i < MAX_PLAYERS; i++) {
      if (i != 0) {
        if (counts[i] != counts[0]) {
          gMultiplayerRanks[order[i]] = RANK_LOST;
        } else {
          goto draw;
        }
      } else if (counts[0] == counts[1]) {
      draw:
        gMultiplayerRanks[order[i]] = RANK_DRAW;
      } else {
        gMultiplayerRanks[order[0]] = i;
      }
    }

    for (i = 0; i < MAX_PLAYERS; i++) {
      if (gMultiplayerPlayerTasks[i] != NULL) {
        CreateMultiplayerFinishResult(i, gMultiplayerRanks[i]);
      }
    }
  } else if (gGameMode == GAME_MODE_TEAM_PLAY) {
    for (i = 0; i < MAX_PLAYERS && gMultiplayerPlayerTasks[i] != NULL; i++) {
      counts[TEAM_OF(i)] += gMultiplayerCharRings[i];
    }

    if (counts[0] < counts[1]) {
      XOR_SWAP(counts[0], counts[1]);
      XOR_SWAP(order[0], order[1]);
    }

    if (counts[0] == counts[1]) {
      for (i = 0; i < MAX_PLAYERS; i++) {
        if (gMultiplayerPlayerTasks[i] != NULL) {
          gMultiplayerRanks[i] = RANK_DRAW;
        }
      }
    } else {
      for (i = 0; i < MAX_PLAYERS; i++) {
        if (gMultiplayerPlayerTasks[i] != NULL) {
          if (TEAM_OF(i) == order[0]) {
            gMultiplayerRanks[i] = RANK_FIRST;
          } else {
            gMultiplayerRanks[i] = RANK_LOST;
          }
        }
      }
    }

    for (i = 0; i < MAX_PLAYERS; i++) {
      if (gMultiplayerPlayerTasks[i] != NULL) {
        CreateMultiplayerFinishResult(i, gMultiplayerRanks[i]);
      }
    }
  } else if (gGameMode != GAME_MODE_COLLECT_RINGS) {
    gLoadedSaveGame.score += (s16)gRingCount;

    if (gCourseTime > MAX_COURSE_TIME || ((gStageFlags & STAGE_FLAG_TIMER_REVERSED) && gCourseTime == 0)) {
      finished = 0;
      if (gGameMode != GAME_MODE_MULTI_PLAYER && gGameMode != GAME_MODE_TEAM_PLAY) {
        for (j = 0; j < MAX_PLAYERS && gMultiplayerPlayerTasks[j] != NULL; j++) {
          if ((s8)gMultiplayerRanks[j] != RANK_NONE) {
            finished++;
          }
        }

        if (finished == 0) {
          result = RANK_DRAW;
        } else if (finished == j - 1) {
          result = finished;
        } else {
          result = RANK_TIME_OVER;
        }
      } else {
        result = RANK_DRAW;
      }

      for (j = 0; j < MAX_PLAYERS && gMultiplayerPlayerTasks[j] != NULL; j++) {
        if ((s8)gMultiplayerRanks[j] == RANK_NONE || gGameMode == GAME_MODE_MULTI_PLAYER
            || gGameMode == GAME_MODE_TEAM_PLAY) {
          CreateMultiplayerFinishResult(j, result);
        }
      }
    }
  }
}

/** Task_RoundOver, 0x0801A0CC: the words shown for four seconds once everything told to the others has been sent, then
 *  the music fades out and the screen starts to. Collecting rings has no wait. */
void Task_RoundOver(void) {
  u32 frames = 0;
  struct RoundOver *over = TASK_DATA(gCurTask);

  if (gGameMode != GAME_MODE_COLLECT_RINGS) {
    frames = 240;
  }

  if (gUnknown_03005014 == gUnknown_03005000) {
    if (over->timer++ > frames) {
      gBldRegs.bldCnt = BLEND_ALL_TO_WHITE;
      gBldRegs.bldY = 0;

      m4aMPlayFadeOut(&gMPlayInfo_BGM, 4);
      m4aMPlayFadeOut(&gMPlayInfo_SE1, 4);
      m4aMPlayFadeOut(&gMPlayInfo_SE2, 4);
      m4aMPlayFadeOut(&gMPlayInfo_SE3, 4);

      over->timer = 0;
      gCurTask->main = CODE(Task_TransitionToResultsScreen);
    }
  }
}

/** Task_TransitionToResultsScreen, 0x0801A160: the fade to white, then the results' screen. After collecting rings
 *  the players are put in order first, by the rings each has, and the winner's rounds counted. */
void Task_TransitionToResultsScreen(void) {
  u32 i;
  struct RoundOver *over = TASK_DATA(gCurTask);

  over->timer += 0x40;
  gBldRegs.bldY = over->timer >> 8;

  if (over->timer >= 0x1000) {
    gBldRegs.bldCnt = BLEND_ALL_TO_WHITE;
    gBldRegs.bldY = 0;

    if (gGameMode == GAME_MODE_COLLECT_RINGS) {
      u8 order[MAX_PLAYERS];
      u8 counts[MAX_PLAYERS];

      memcpy(order, gUnknown_080B8498, MAX_PLAYERS);
      memset(counts, 0, MAX_PLAYERS);
      COPY_FOUR(counts, gMultiplayerCharRings);

      for (i = 0; i < MAX_PLAYERS; i++) {
        s32 j;

        for (j = 0; j < MAX_PLAYERS - 1 - i; j++) {
          if (counts[j] < counts[j + 1]) {
            XOR_SWAP(counts[j], counts[j + 1]);
            XOR_SWAP(order[j], order[j + 1]);
          }
        }
      }

      for (i = 0; i < MAX_PLAYERS; i++) {
        if (i != 0) {
          if (counts[i] != counts[0]) {
            gMultiplayerRanks[order[i]] = i;
            gMultiplayerCharacters[order[i]] = 1;
          } else {
            goto draw;
          }
        } else if (counts[0] == counts[1]) {
        draw:
          gMultiplayerRanks[order[i]] = i;
          gMultiplayerCharacters[order[i]] = 2;
        } else {
          gMultiplayerRanks[order[0]] = i;
          gMPRingCollectWins[order[0]]++;
          gMultiplayerCharacters[order[0]] = i;
        }
      }
    }

    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;

    if (gGameMode != GAME_MODE_COLLECT_RINGS) {
      DMA3_FILL32(0, gMultiSioSend, sizeof(union SioPacket));
      CreateMultiplayerResultsScreen(1);
    } else {
      DMA3_FILL32(0, gMultiSioSend, sizeof(union SioPacket));
      CreateMultiplayerSinglePakResultsScreen(1);
    }
  }
}
