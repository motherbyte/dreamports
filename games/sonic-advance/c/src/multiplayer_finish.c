// The end of a round of a multiplayer game: each player's place worked out and shown, then the screen fades to white
// and the results open.
#include "core.h"
#include "dma.h"
#include "save.h"
#include "stage.h"
#include "stage_init.h"
#include "multiplayer.h"
#include "task.h"
#include "time.h"
#include "time_memcpy.h"
#include "time_memset.h"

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

  TIME(0x08019D6C, 0x08019D7E, 0x0809B2C5u);
  memcpy(order, gUnknown_080B8498, MAX_PLAYERS);
  TIME_MEMCPY(IW, ROM, MAX_PLAYERS);
  TIME(0x08019D80, 0x08019D8A, 0x0809B325u);
  memset(counts, 0, MAX_PLAYERS);
  TIME_MEMSET(TRUE, MAX_PLAYERS);

  TIME(0x08019D8C, 0x08019D9C, 0x08001589u);
  t = TaskCreate(CODE(Task_RoundOver), sizeof(struct RoundOver), 0x2000, 0, NULL);
  over = TASK_DATA(t);
  over->timer = 0;

  TIME(0x08019D9E, 0x08019DB0, gGameMode == GAME_MODE_COLLECT_RINGS ? 0x08019DC1u : 0x08019DB3u, IW, IW, IW);
  if (gGameMode != GAME_MODE_COLLECT_RINGS) {
    gUnknown_03005040[0] = 0xFF;
    TIME(0x08019DB2, 0x08019DBE, 0x080977E5u, IW);
    m4aSongNumStart(SONG_ROUND_OVER);
  }

  TIME(0x08019DC0, 0x08019DC4, gGameMode != GAME_MODE_CHAO_HUNT ? 0x08019EB1u : 0x08019DC7u, IW);
  if (gGameMode == GAME_MODE_CHAO_HUNT) {
    TIME(0x08019DC6, 0x08019DD0, 0x08019DD3u, IW);
    COPY_FOUR(counts, gMultiplayerCharRings);

    for (i = 0; i < MAX_PLAYERS; i++) {
      u32 j;

#ifndef MATCHING
      TIME(0x08019DD2, 0x08019DD6, 0 >= MAX_PLAYERS - 1 - i ? 0x08019E21u : 0x08019DD9u);
      if (i < MAX_PLAYERS - 1) TIME(0x08019DD8, 0x08019DDA, 0x08019DDDu);
#endif
      for (j = 0; j < MAX_PLAYERS - 1 - i; j++) {
        TIME(0x08019DDC, 0x08019DE8, counts[j] >= counts[j + 1] ? 0x08019E1Bu : 0x08019DEBu, IW, IW);
        if (counts[j] < counts[j + 1]) {
          TIME(0x08019DEA, 0x08019E18, 0x08019E1Bu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
          XOR_SWAP(counts[j], counts[j + 1]);
          XOR_SWAP(order[j], order[j + 1]);
        }
        TIME(0x08019E1A, 0x08019E1E, j + 1 < MAX_PLAYERS - 1 - i ? 0x08019DDDu : 0x08019E21u);
      }
      TIME(0x08019E20, 0x08019E2A, i + 1 < MAX_PLAYERS ? 0x08019DD3u : 0x08019E2Du);
    }

    TIME(0x08019E2C, 0x08019E32, 0x08019E35u);
    for (i = 0; i < MAX_PLAYERS; i++) {
#ifndef MATCHING
      TIME(0x08019E34, 0x08019E36, i == 0 ? 0x08019E65u : 0x08019E39u);
      if (i != 0) TIME(0x08019E38, 0x08019E40, counts[i] == counts[0] ? 0x08019E6Du : 0x08019E43u, IW, IW);
      else TIME(0x08019E64, 0x08019E6A, counts[0] != counts[1] ? 0x08019E77u : 0x08019E6Du, IW, IW);
#endif
      if (i != 0) {
        if (counts[i] != counts[0]) {
          TIME(0x08019E42, 0x08019E4A, 0x08019E7Fu, IW, IW);
          gMultiplayerRanks[order[i]] = RANK_LOST;
        } else {
          goto draw;
        }
      } else if (counts[0] == counts[1]) {
      draw:
        gMultiplayerRanks[order[i]] = RANK_DRAW;
        TIME(0x08019E6C, 0x08019E74, 0x08019E7Fu, IW, IW);
      } else {
        TIME(0x08019E76, 0x08019E7C, 0x08019E7Fu, IW, IW);
        gMultiplayerRanks[order[0]] = i;
      }
      TIME(0x08019E7E, 0x08019E84, i + 1 < MAX_PLAYERS ? 0x08019E35u : 0x08019E87u);
    }

    for (i = 0; i < MAX_PLAYERS; i++) {
#ifndef MATCHING
      if (i == 0) TIME(0x08019E86, 0x08019E88, 0x08019E8Bu);
      TIME(0x08019E8A, 0x08019E8E, gMultiplayerPlayerTasks[i] == NULL ? 0x08019E9Fu : 0x08019E91u, IW);
#endif
      if (gMultiplayerPlayerTasks[i] != NULL) {
        TIME(0x08019E90, 0x08019E9C, 0x08019BD1u, IW);
        CreateMultiplayerFinishResult(i, gMultiplayerRanks[i]);
      }
      TIME(0x08019E9E, 0x08019EA4, i + 1 < MAX_PLAYERS ? 0x08019E8Bu : 0x08019EA7u);
    }
    TIME(0x08019EA6, 0x08019EA6, 0x0801A0B3u);
  } else if (gGameMode == GAME_MODE_TEAM_PLAY) {
#ifndef MATCHING
    TIME(0x08019EB0, 0x08019EB2, 0x08019EB7u);
    TIME(0x08019EB6, 0x08019EC0, gMultiplayerPlayerTasks[0] == NULL ? 0x08019EF3u : 0x08019EC3u, IW);
    if (gMultiplayerPlayerTasks[0] != NULL) TIME(0x08019EC2, 0x08019ECC, 0x08019ECFu, IW);
#endif
    for (i = 0; i < MAX_PLAYERS && gMultiplayerPlayerTasks[i] != NULL; i++) {
      counts[TEAM_OF(i)] += gMultiplayerCharRings[i];
#ifndef MATCHING
      TIME(0x08019ECE, 0x08019EEA, i + 1 > 3 ? 0x08019EF3u : 0x08019EEDu, IW, IW, IW);
      if (i + 1 < MAX_PLAYERS) TIME(0x08019EEC, 0x08019EF0, gMultiplayerPlayerTasks[i + 1] != NULL ? 0x08019ECFu :
                                    0x08019EF3u, IW);
#endif
    }
    TIME(0x08019EF2, 0x08019EFA, counts[0] >= counts[1] ? 0x08019F27u : 0x08019EFDu, IW, IW);

    if (counts[0] < counts[1]) {
      XOR_SWAP(counts[0], counts[1]);
      XOR_SWAP(order[0], order[1]);
      TIME(0x08019EFC, 0x08019F24, 0x08019F27u, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    }

    TIME(0x08019F26, 0x08019F2E, counts[0] != counts[1] ? 0x08019F5Du : 0x08019F31u, IW, IW);
    if (counts[0] == counts[1]) {
      TIME(0x08019F30, 0x08019F36, 0x08019F39u);
      for (i = 0; i < MAX_PLAYERS; i++) {
        TIME(0x08019F38, 0x08019F3C, gMultiplayerPlayerTasks[i] == NULL ? 0x08019F43u : 0x08019F3Fu, IW);
        if (gMultiplayerPlayerTasks[i] != NULL) {
          TIME(0x08019F3E, 0x08019F40, 0x08019F43u, IW);
          gMultiplayerRanks[i] = RANK_DRAW;
        }
        TIME(0x08019F42, 0x08019F48, i + 1 < MAX_PLAYERS ? 0x08019F39u : 0x08019F4Bu);
      }
      TIME(0x08019F4A, 0x08019F4A, 0x08019F9Fu);
    } else {
      TIME(0x08019F5C, 0x08019F62, 0x08019F65u);
      for (i = 0; i < MAX_PLAYERS; i++) {
        TIME(0x08019F64, 0x08019F68, gMultiplayerPlayerTasks[i] == NULL ? 0x08019F95u : 0x08019F6Bu, IW);
        if (gMultiplayerPlayerTasks[i] != NULL) {
          TIME(0x08019F6A, 0x08019F7C, TEAM_OF(i) != order[0] ? 0x08019F91u : 0x08019F7Fu, IW, IW);
          if (TEAM_OF(i) == order[0]) {
            TIME(0x08019F7E, 0x08019F80, 0x08019F93u);
            gMultiplayerRanks[i] = RANK_FIRST;
          } else {
            TIME(0x08019F90, 0x08019F90, 0x08019F93u);
            gMultiplayerRanks[i] = RANK_LOST;
          }
          TIME(0x08019F92, 0x08019F92, 0x08019F95u, IW);
        }
        TIME(0x08019F94, 0x08019F9C, i + 1 < MAX_PLAYERS ? 0x08019F65u : 0x08019F9Fu);
      }
    }
    TIME(0x08019F9E, 0x08019FA0, 0x08019FA3u);

    for (i = 0; i < MAX_PLAYERS; i++) {
      TIME(0x08019FA2, 0x08019FA6, gMultiplayerPlayerTasks[i] == NULL ? 0x08019FB7u : 0x08019FA9u, IW);
      if (gMultiplayerPlayerTasks[i] != NULL) {
        TIME(0x08019FA8, 0x08019FB4, 0x08019BD1u, IW);
        CreateMultiplayerFinishResult(i, gMultiplayerRanks[i]);
      }
      TIME(0x08019FB6, 0x08019FBC, i + 1 < MAX_PLAYERS ? 0x08019FA3u : 0x08019FBFu);
    }
    TIME(0x08019FBE, 0x08019FBE, 0x0801A0B3u);
  } else if (gGameMode != GAME_MODE_COLLECT_RINGS) {
    gLoadedSaveGame.score += (s16)gRingCount;

#ifndef MATCHING
    TIME(0x08019EB0, 0x08019EB2, 0x08019EB5u);
    TIME(0x08019EB4, 0x08019EB4, 0x08019FC9u);
    TIME(0x08019FC8, 0x08019FCA, 0x08019FCDu);
    TIME(0x08019FCC, 0x08019FE8, gCourseTime > MAX_COURSE_TIME ? 0x08019FFBu : 0x08019FEBu, IW, IW, IW, IW);
    if (gCourseTime <= MAX_COURSE_TIME) TIME(0x08019FEA, 0x08019FF4, !(gStageFlags & STAGE_FLAG_TIMER_REVERSED) ?
                                             0x0801A0B3u : 0x08019FF7u, IW);
    if (gCourseTime <= MAX_COURSE_TIME && (gStageFlags & STAGE_FLAG_TIMER_REVERSED)) TIME(0x08019FF6, 0x08019FF8,
                                                                                          gCourseTime != 0 ? 0x0801A0B3u
                                                                                          : 0x08019FFBu);
#endif
    if (gCourseTime > MAX_COURSE_TIME || ((gStageFlags & STAGE_FLAG_TIMER_REVERSED) && gCourseTime == 0)) {
      finished = 0;
#ifndef MATCHING
      TIME(0x08019FFA, 0x08019FFE, gGameMode == GAME_MODE_MULTI_PLAYER ? 0x0801A069u : 0x0801A001u);
      if (gGameMode != GAME_MODE_MULTI_PLAYER) TIME(0x0801A000, 0x0801A002, gGameMode == GAME_MODE_TEAM_PLAY ?
                                                    0x0801A069u : 0x0801A005u);
#endif
      if (gGameMode != GAME_MODE_MULTI_PLAYER && gGameMode != GAME_MODE_TEAM_PLAY) {
#ifndef MATCHING
        TIME(0x0801A004, 0x0801A00E, gMultiplayerPlayerTasks[0] == NULL ? 0x0801A035u : 0x0801A011u, IW);
        if (gMultiplayerPlayerTasks[0] != NULL) TIME(0x0801A010, 0x0801A016, 0x0801A019u);
#endif
        for (j = 0; j < MAX_PLAYERS && gMultiplayerPlayerTasks[j] != NULL; j++) {
          TIME(0x0801A018, 0x0801A022, (s8)gMultiplayerRanks[j] == RANK_NONE ? 0x0801A027u : 0x0801A025u, IW);
          if ((s8)gMultiplayerRanks[j] != RANK_NONE) {
            TIME(0x0801A024, 0x0801A024, 0x0801A027u);
            finished++;
          }
#ifndef MATCHING
          TIME(0x0801A026, 0x0801A02C, j + 1 > 3 ? 0x0801A035u : 0x0801A02Fu);
          if (j + 1 < MAX_PLAYERS) TIME(0x0801A02E, 0x0801A032, gMultiplayerPlayerTasks[j + 1] != NULL ? 0x0801A019u :
                                        0x0801A035u, IW);
#endif
        }
#ifndef MATCHING

        TIME(0x0801A034, 0x0801A036, finished != 0 ? 0x0801A059u : 0x0801A039u);
        if (finished == 0) TIME(0x0801A038, 0x0801A03A, 0x0801A06Fu);
        else TIME(0x0801A058, 0x0801A05C, finished != j - 1 ? 0x0801A065u : 0x0801A05Fu);
#endif

        if (finished == 0) {
          result = RANK_DRAW;
        } else if (finished == j - 1) {
          TIME(0x0801A05E, 0x0801A062, 0x0801A06Fu);
          result = finished;
        } else {
          TIME(0x0801A064, 0x0801A066, 0x0801A06Fu);
          result = RANK_TIME_OVER;
        }
      } else {
        TIME(0x0801A068, 0x0801A06C, 0x0801A06Fu);
        result = RANK_DRAW;
      }

#ifndef MATCHING
      TIME(0x0801A06E, 0x0801A076, gMultiplayerPlayerTasks[0] == NULL ? 0x0801A0B3u : 0x0801A079u, IW);
      if (gMultiplayerPlayerTasks[0] != NULL) TIME(0x0801A078, 0x0801A07A, 0x0801A07Du);
#endif
      for (j = 0; j < MAX_PLAYERS && gMultiplayerPlayerTasks[j] != NULL; j++) {
#ifndef MATCHING
        TIME(0x0801A07C, 0x0801A088, (s8)gMultiplayerRanks[j] == RANK_NONE ? 0x0801A097u : 0x0801A08Bu, IW);
        if ((s8)gMultiplayerRanks[j] != RANK_NONE) {
          TIME(0x0801A08A, 0x0801A090, gGameMode == GAME_MODE_MULTI_PLAYER ? 0x0801A097u : 0x0801A093u, IW);
          if (gGameMode != GAME_MODE_MULTI_PLAYER) TIME(0x0801A092, 0x0801A094, gGameMode != GAME_MODE_TEAM_PLAY ?
                                                        0x0801A0A1u : 0x0801A097u);
        }
#endif
        if ((s8)gMultiplayerRanks[j] == RANK_NONE || gGameMode == GAME_MODE_MULTI_PLAYER
            || gGameMode == GAME_MODE_TEAM_PLAY) {
          TIME(0x0801A096, 0x0801A09E, 0x08019BD1u);
          CreateMultiplayerFinishResult(j, result);
        }
#ifndef MATCHING
        TIME(0x0801A0A0, 0x0801A0A4, j + 1 > 3 ? 0x0801A0B3u : 0x0801A0A7u);
        if (j + 1 < MAX_PLAYERS) TIME(0x0801A0A6, 0x0801A0B0, gMultiplayerPlayerTasks[j + 1] != NULL ? 0x0801A07Du :
                                      0x0801A0B3u, IW);
#endif
      }
    }
  }
  TIME(0x0801A0B2, 0x0801A0BE, BACK);
}

/** Task_RoundOver, 0x0801A0CC: the words shown for four seconds once everything told to the others has been sent, then
 *  the music fades out and the screen starts to. Collecting rings has no wait. */
void Task_RoundOver(void) {
  u32 frames = 0;
  struct RoundOver *over = TASK_DATA(gCurTask);

  TIME(0x0801A0CC, 0x0801A0E2, gGameMode == GAME_MODE_COLLECT_RINGS ? 0x0801A0E7u : 0x0801A0E5u, IW, IW, IW);
  if (gGameMode != GAME_MODE_COLLECT_RINGS) {
    TIME(0x0801A0E4, 0x0801A0E4, 0x0801A0E7u);
    frames = 240;
  }

  TIME(0x0801A0E6, 0x0801A0F0, gUnknown_03005014 != gUnknown_03005000 ? 0x0801A133u : 0x0801A0F3u, IW, IW);
  if (gUnknown_03005014 == gUnknown_03005000) {
    TIME(0x0801A0F2, 0x0801A0FE, over->timer <= frames ? 0x0801A133u : 0x0801A101u, IW, IW);
    if (over->timer++ > frames) {
      gBldRegs.bldCnt = BLEND_ALL_TO_WHITE;
      gBldRegs.bldY = 0;

      TIME(0x0801A100, 0x0801A110, 0x0809797Du, IW, IW);
      m4aMPlayFadeOut(&gMPlayInfo_BGM, 4);
      TIME(0x0801A112, 0x0801A118, 0x0809797Du);
      m4aMPlayFadeOut(&gMPlayInfo_SE1, 4);
      TIME(0x0801A11A, 0x0801A120, 0x0809797Du);
      m4aMPlayFadeOut(&gMPlayInfo_SE2, 4);
      TIME(0x0801A122, 0x0801A128, 0x0809797Du);
      m4aMPlayFadeOut(&gMPlayInfo_SE3, 4);

      over->timer = 0;
      gCurTask->main = CODE(Task_TransitionToResultsScreen);
      TIME(0x0801A12A, 0x0801A130, 0x0801A133u, IW, IW, IW);
    }
  }
  TIME(0x0801A132, 0x0801A136, BACK);
}

/** Task_TransitionToResultsScreen, 0x0801A160: the fade to white, then the results' screen. After collecting rings
 *  the players are put in order first, by the rings each has, and the winner's rounds counted. */
void Task_TransitionToResultsScreen(void) {
  u32 i;
  struct RoundOver *over = TASK_DATA(gCurTask);

  over->timer += 0x40;
  gBldRegs.bldY = over->timer >> 8;

#ifndef MATCHING
  TIME(0x0801A160, 0x0801A18C, over->timer >= 0x1000 ? 0x0801A191u : 0x0801A18Fu, IW, IW, IW, IW, IW, IW);
  if (over->timer < 0x1000) TIME(0x0801A18E, 0x0801A18E, 0x0801A32Bu);
#endif
  if (over->timer >= 0x1000) {
    gBldRegs.bldCnt = BLEND_ALL_TO_WHITE;
    gBldRegs.bldY = 0;

#ifndef MATCHING
    TIME(0x0801A190, 0x0801A1A2, gGameMode == GAME_MODE_COLLECT_RINGS ? 0x0801A1A7u : 0x0801A1A5u, IW, IW, IW);
    if (gGameMode != GAME_MODE_COLLECT_RINGS) TIME(0x0801A1A4, 0x0801A1A4, 0x0801A2A7u);
#endif
    if (gGameMode == GAME_MODE_COLLECT_RINGS) {
      u8 order[MAX_PLAYERS];
      u8 counts[MAX_PLAYERS];

      TIME(0x0801A1A6, 0x0801A1AE, 0x0809B2C5u);
      memcpy(order, gUnknown_080B8498, MAX_PLAYERS);
      TIME_MEMCPY(IW, ROM, MAX_PLAYERS);
      TIME(0x0801A1B0, 0x0801A1BA, 0x0809B325u);
      memset(counts, 0, MAX_PLAYERS);
      TIME_MEMSET(TRUE, MAX_PLAYERS);
      COPY_FOUR(counts, gMultiplayerCharRings);
      TIME(0x0801A1BC, 0x0801A1C8, 0x0801A1CBu, IW);

      for (i = 0; i < MAX_PLAYERS; i++) {
        s32 j;

#ifndef MATCHING
        TIME(0x0801A1CA, 0x0801A1CE, i >= MAX_PLAYERS - 1 ? 0x0801A213u : 0x0801A1D1u);
        if (i < MAX_PLAYERS - 1) TIME(0x0801A1D0, 0x0801A1D2, 0x0801A1D5u);
#endif
        for (j = 0; j < MAX_PLAYERS - 1 - i; j++) {
          TIME(0x0801A1D4, 0x0801A1E0, counts[j] >= counts[j + 1] ? 0x0801A20Du : 0x0801A1E3u, IW, IW);
          if (counts[j] < counts[j + 1]) {
            TIME(0x0801A1E2, 0x0801A20A, 0x0801A20Du, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
            XOR_SWAP(counts[j], counts[j + 1]);
            XOR_SWAP(order[j], order[j + 1]);
          }
          TIME(0x0801A20C, 0x0801A210, j + 1 < (s32)(MAX_PLAYERS - 1 - i) ? 0x0801A1D5u : 0x0801A213u);
        }
        TIME(0x0801A212, 0x0801A21C, i + 1 < MAX_PLAYERS ? 0x0801A1CBu : 0x0801A21Fu);
      }

      TIME(0x0801A21E, 0x0801A22C, 0x0801A22Fu);
      for (i = 0; i < MAX_PLAYERS; i++) {
#ifndef MATCHING
        TIME(0x0801A22E, 0x0801A230, i == 0 ? 0x0801A271u : 0x0801A233u);
        if (i != 0) TIME(0x0801A232, 0x0801A23A, counts[i] == counts[0] ? 0x0801A279u : 0x0801A23Du, IW, IW);
        else TIME(0x0801A270, 0x0801A276, counts[0] != counts[1] ? 0x0801A289u : 0x0801A279u, IW, IW);
#endif
        if (i != 0) {
          if (counts[i] != counts[0]) {
            TIME(0x0801A23C, 0x0801A24A, 0x0801A29Fu, IW, IW, IW, IW);
            gMultiplayerRanks[order[i]] = i;
            gMultiplayerCharacters[order[i]] = 1;
          } else {
            goto draw;
          }
        } else if (counts[0] == counts[1]) {
        draw:
          gMultiplayerRanks[order[i]] = i;
          gMultiplayerCharacters[order[i]] = 2;
          TIME(0x0801A278, 0x0801A286, 0x0801A29Fu, IW, IW, IW, IW);
        } else {
          gMultiplayerRanks[order[0]] = i;
          gMPRingCollectWins[order[0]]++;
          gMultiplayerCharacters[order[0]] = i;
          TIME(0x0801A288, 0x0801A29C, 0x0801A29Fu, IW, IW, IW, IW, IW, IW, IW);
        }
        TIME(0x0801A29E, 0x0801A2A4, i + 1 < MAX_PLAYERS ? 0x0801A22Fu : 0x0801A2A7u);
      }
    }

    TIME(0x0801A2A6, 0x0801A2AC, 0x08001955u);
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;

    TIME(0x0801A2AE, 0x0801A2CA, gGameMode == GAME_MODE_COLLECT_RINGS ? 0x0801A311u : 0x0801A2CDu, IW, IW, IW, IW, IW,
         IW);
    if (gGameMode != GAME_MODE_COLLECT_RINGS) {
      DMA3_FILL32(0, gMultiSioSend, sizeof(union SioPacket));
      TIME(0x0801A2CC, 0x0801A2E4, 0x0803A921u, DMA3);
#ifndef MATCHING
      {
        extern void sa_ach_chao_hunt_results(void);
        sa_ach_chao_hunt_results();
      }
#endif
      CreateMultiplayerResultsScreen(1);
      TIME(0x0801A2E6, 0x0801A2E6, 0x0801A32Bu);
    } else {
      DMA3_FILL32(0, gMultiSioSend, sizeof(union SioPacket));
      TIME(0x0801A310, 0x0801A328, 0x0801A751u, DMA3);
      CreateMultiplayerSinglePakResultsScreen(1);
    }
  }
  TIME(0x0801A32A, 0x0801A338, BACK);
}
