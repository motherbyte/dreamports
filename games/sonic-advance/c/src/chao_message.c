// The Chao's screens of a linked game: a strip for each player slides in with their name, a Chao and what it says. One
// shows how each has done against this console before a round, one how the round ended, which goes to the save, and one
// that the link was closed.
#include "background.h"
#include "core.h"
#include "dma.h"
#include "malloc.h"
#include "multiplayer.h"
#include "multiplayer_lobby.h"
#include "save.h"
#include "screen.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "ui.h"
#include "ui_draw.h"
#include "time.h"
#include "time_link.h"

#define MUS_CHAO_RECORDS 6
#define MUS_CHAO_WON 7
#define MUS_CHAO_LOST 8
#define MUS_CHAO_DRAWN 9
#define SE_CHAO_RECORDS 156
#define SE_CHAO_WON 157
#define SE_CHAO_LOST 158
#define SE_CHAO_DRAWN 159
#define SE_CHAO_CLOSED 160
#define SE_LINK_CLOSED 303
#define GAME_MODE_TEAM_RACE 3
#define GAME_MODE_CHAO_HUNT 4
#define GAME_MODE_TEAM_CHAO_HUNT 5
#define TILEMAP_CHAO_MESSAGE 88
#define ANIM_CHAO 885
#define ANIM_WORDS_JAPANESE 897
#define ANIM_WORDS_ENGLISH 883
/** What a console sends to say its player went on from the results. */
#define PACKET_RESULTS_DONE 0xB0
/** How far a strip is off the screen before it comes in and after it goes. */
#define STRIP_AWAY 240
#define STRIP_SPEED 16
#define MAX_COUNTED 99
#define RANK_NONE 4

/** What the screen is for. */
enum ChaoMessageMode { CHAO_RECORDS, CHAO_RESULTS, CHAO_LINK_CLOSED };
/** How a round ended for this console's player. */
enum ChaoResult { RESULT_WON, RESULT_LOST, RESULT_DRAWN };

/** One of the save's counts one higher, 99 at most. */
#define COUNT_UP(count) \
  ++(count);            \
  if ((count) > MAX_COUNTED) (count) = MAX_COUNTED
/** The save's counts against the player `i` of the link. */
#define SCORE(i) gLoadedSaveGame.multiplayerScores[gUnknown_03005008[i]]
#define RANK(i) ((s8)gMultiplayerRanks[i])
#define OWN_RANK RANK(SIO_MULTI_ID)
#define IS_TEAM_GAME (gGameMode == GAME_MODE_TEAM_RACE || gGameMode == GAME_MODE_TEAM_CHAO_HUNT)
/** Which team the console `id` is on. */
#define TEAM(id) ((s32)(gMultiplayerConnections & (0x10 << (id))) >> ((id) + 4))
#define TASK_PARENT(t) TASK_AT((t)->parent)

/** The screen's task: its background, each player's Chao and what it says, how far each strip is from its place, how
 *  far down the first is, for how long it has been up, the players, what it's for and how the round ended. */
struct ChaoMessage {
  /* 0x00 */ struct Background bg;
  /* 0x40 */ u8 chao[MAX_PLAYERS];
  /* 0x44 */ u8 words[MAX_PLAYERS];
  /* 0x48 */ s16 x[MAX_PLAYERS];
  /* 0x50 */ s16 top;
  /* 0x52 */ u16 frame;
  /* 0x54 */ u8 players;
  /* 0x55 */ u8 mode;
  /* 0x56 */ u8 result;
};

/** A Chao or its words, a task of its own: its place on the strip and whose the strip is. */
struct ChaoMessageSprite {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s16 x;
  /* 0x32 */ s16 y;
  /* 0x34 */ u8 player;
};

/** The names' task: a line for each player, where the first letter of the first is, and the letters' tiles. */
struct ChaoMessageNames {
  /* 0x00 */ struct GameOverB lines[MAX_PLAYERS];
  /* 0x60 */ s16 x;
  /* 0x62 */ s16 y;
  /* 0x64 */ void *tiles;
};

extern u8 gUnknown_030058A8[6][2];   // each player's wins and losses against this console's
extern u8 gUnknown_030058B4;         // how many players there are
extern u8 gUnknown_030058B8[4];

void m4aSoundVSyncOn(void);
void MultiSioStop(void);
void sub_8018538(void);
void CreateMultiplayerContinueScreen(void);

void CreateMultiplayerResultsScreen(u8 mode);
void sub_803AB60(struct ChaoMessage *message);
void Task_ChaoMessageInit(void);
void Task_803B7AC(void);
void sub_803B944(void);
void sub_803BAD4(void);
void sub_803BC64(void);
void sub_803BE0C(void);
void sub_803BEB8(void);
void sub_803BFE8(void);
void Task_803C130(void);
void TaskDestructor_803C184(struct Task *t);
void TaskDestructor_803C198(struct Task *t);

/** CreateMultiplayerResultsScreen, 0x0803A920: the screen for `mode`: its task, what each player's Chao shows, its
 *  background and its music. */
void CreateMultiplayerResultsScreen(u8 mode) {
  struct Background *bg;
  struct ChaoMessage *message;
  u8 result;
  u8 i;

  gUnknown_030058B8[0] = 0;
  gUnknown_030058B8[1] = 0;
  gUnknown_030058B8[2] = 0;
  gUnknown_030058B8[3] = 0;
  gMultiplayerMissingHeartbeats[3] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[0] = 0;
  gUnknown_030058B4 = 0;

  for (i = 0; i < MAX_PLAYERS; i++) {
    if (PLAYER_CONNECTED(i)) gUnknown_030058B4 += 1;
  }

  message = TASK_DATA(TaskCreate(CODE(Task_ChaoMessageInit), sizeof(struct ChaoMessage), 0x2000, 0, NULL));
  bg = &message->bg;
  message->mode = mode;
  message->players = gUnknown_030058B4;
  sub_803AB60(message);
  message->x[0] = -STRIP_AWAY;
  message->x[1] = STRIP_AWAY;
  message->x[2] = -STRIP_AWAY;
  message->x[3] = STRIP_AWAY;
  gDispCnt = 0x3140;
  gBgCntRegs[0] = 0x4803;
  gBgScrollRegs[0][0] = 256;
  gBgScrollRegs[0][1] = 0;

  gWinRegs[0] = DISPLAY_WIDTH;
  gWinRegs[2] = DISPLAY_HEIGHT;
  gWinRegs[4] = 0x31;
  gWinRegs[5] = 0x31;
  gBldRegs.bldCnt = 0xBF;
  gBldRegs.bldY = 0x10;

  DMA3_FILL32(0, VRAM + 0x1FE0, 0x40);

  gBgSprites_Unknown1[0] = 0xFF;
  gBgSprites_Unknown2[0][0] = 0;
  gBgSprites_Unknown2[0][1] = 0;
  gBgSprites_Unknown2[0][2] = -1;
  gBgSprites_Unknown2[0][3] = 0x40;

  bg->graphics.dest = (void *)VRAM;
  bg->graphics.anim = 0xFF;
  bg->layoutVram = (u16 *)(VRAM + 0x4000);
  bg->unk18 = 0;
  bg->unk1A = 0;
  bg->tilemapId = TILEMAP_CHAO_MESSAGE;
  bg->unk1E = 0;
  bg->unk20 = 0;
  bg->unk22 = 0;
  bg->unk24 = 0;
  bg->targetTilesX = 30;
  bg->targetTilesY = 20;
  bg->paletteOffset = 0;
  bg->flags = 0;
  DrawBackground(bg);

  *gBgPalette = 0x7B60;
  gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;

  switch (message->mode) {
    case CHAO_RECORDS:
      m4aSongNumStart(MUS_CHAO_RECORDS);
      break;
    case CHAO_RESULTS:
      result = message->result;
      if (result == RESULT_WON) {
        m4aSongNumStart(MUS_CHAO_WON);
      } else if (result == RESULT_LOST) {
        m4aSongNumStart(MUS_CHAO_LOST);
      } else {
        m4aSongNumStart(MUS_CHAO_DRAWN);
      }
      break;
    case CHAO_LINK_CLOSED:
      m4aSongNumStart(SE_LINK_CLOSED);
      break;
  }
}

/** sub_803AB60, 0x0803AB30 to 0x0803B52E: how far down the strips start, and what each player's Chao shows and says:
 *  before a round, who has the better of whom on the save, and after one, how each ended, each player's result counted
 *  on the save too. */
void sub_803AB60(struct ChaoMessage *message) {
  u8 ahead;
  u8 behind;
  u8 winners;
  u8 i;
  u8 unranked;

  switch (message->players) {
    case 2:
      message->top = 40;
      break;
    case 3:
      message->top = 20;
      break;
    default:
    case 0:
    case 1:
    case 4:
      message->top = 0;
      break;
  }

  switch (message->mode) {
    case CHAO_RECORDS:
      ahead = 0;
      behind = 0;
      for (i = 0; i < message->players; i++) {
        u32 slot = gUnknown_03005008[i];
        if (i != SIO_MULTI_ID) {
          if (slot < 10) {
            gUnknown_030058A8[i][0] = gLoadedSaveGame.multiplayerScores[slot].wins;
            gUnknown_030058A8[i][1] = gLoadedSaveGame.multiplayerScores[slot].losses;
          } else {
            gUnknown_030058A8[i][0] = 0;
            gUnknown_030058A8[i][1] = 0;
          }

          if (gUnknown_030058A8[i][0] > gUnknown_030058A8[i][1]) {
            message->words[i] = 6;
            message->chao[i] = 6;
            ahead++;
          } else if (gUnknown_030058A8[i][0] < gUnknown_030058A8[i][1]) {
            message->words[i] = 1;
            message->chao[i] = 1;
            behind++;
          } else {
            message->words[i] = 0;
            message->chao[i] = 0;
          }
        }
      }

      if (ahead > behind) {
        message->words[SIO_MULTI_ID] = 1;
        message->chao[SIO_MULTI_ID] = 1;
      } else if (ahead < behind) {
        message->words[SIO_MULTI_ID] = 6;
        message->chao[SIO_MULTI_ID] = 6;
      } else {
        message->words[SIO_MULTI_ID] = 0;
        message->chao[SIO_MULTI_ID] = 0;
      }
      break;
    case CHAO_RESULTS:
      if (gUnknown_030058B4 == 2 || IS_TEAM_GAME) {
        // two players, or two teams: one side won, or it's drawn
        for (i = 0; i < message->players; i++) {
          switch (RANK(i)) {
            case 0:
              message->words[i] = 2;
              message->chao[i] = 2;
              if (i != SIO_MULTI_ID) {
                if (OWN_RANK == 0) {
                  if (!IS_TEAM_GAME) {
                    COUNT_UP(SCORE(i).draws);
                  }
                } else {
                  COUNT_UP(SCORE(i).losses);
                }
              }
              break;
            default:
            case 1:
              message->words[i] = 3;
              message->chao[i] = 3;
              if (i != SIO_MULTI_ID) {
                if (OWN_RANK == 0) {
                  COUNT_UP(SCORE(i).wins);
                } else if (!IS_TEAM_GAME) {
                  COUNT_UP(SCORE(i).draws);
                }
              }
              break;
            case RANK_NONE:
              message->words[i] = 4;
              message->chao[i] = 4;
              if (i != SIO_MULTI_ID && (!IS_TEAM_GAME || TEAM(i) != TEAM(SIO_MULTI_ID))) {
                COUNT_UP(SCORE(i).draws);
              }
              break;
          }
        }

        if (OWN_RANK == 0) {
          message->result = RESULT_WON;
          COUNT_UP(gLoadedSaveGame.unk425);
        } else if (OWN_RANK == RANK_NONE) {
          message->result = RESULT_DRAWN;
          COUNT_UP(gLoadedSaveGame.unk427);
        } else {
          message->result = RESULT_LOST;
          COUNT_UP(gLoadedSaveGame.unk426);
        }
      } else if (gGameMode == GAME_MODE_CHAO_HUNT) {
        for (i = 0, winners = 0; i < message->players; i++) {
          if (RANK(i) == 0) winners += 1;
        }

        if (winners == 1) {
          for (i = 0; i < message->players; i++) {
            if (RANK(i) == 0) {
              message->words[i] = 2;
              message->chao[i] = 2;
              if (i != SIO_MULTI_ID) {
                COUNT_UP(SCORE(i).losses);
              }
            } else {
              message->words[i] = 3;
              message->chao[i] = 3;
              if (i != SIO_MULTI_ID && OWN_RANK == 0) {
                COUNT_UP(SCORE(i).wins);
              }
            }
          }

          if (OWN_RANK == 0) {
            message->result = RESULT_WON;
            COUNT_UP(gLoadedSaveGame.unk425);
          } else {
            message->result = RESULT_LOST;
            COUNT_UP(gLoadedSaveGame.unk426);
          }
        } else if (winners == 0) {
          for (i = 0; i < message->players; i++) {
            message->words[i] = 4;
            message->chao[i] = 4;
            if (i != SIO_MULTI_ID) {
              COUNT_UP(SCORE(i).draws);
            }
          }
          message->result = RESULT_DRAWN;
          COUNT_UP(gLoadedSaveGame.unk427);
        } else {
          for (i = 0; i < message->players; i++) {
            if (RANK(i) == 0) {
              message->words[i] = 4;
              message->chao[i] = 4;
              if (i != SIO_MULTI_ID) {
                if (OWN_RANK == 0) {
                  COUNT_UP(SCORE(i).draws);
                } else {
                  COUNT_UP(SCORE(i).losses);
                }
              }
            } else {
              message->words[i] = 3;
              message->chao[i] = 3;
              if (i != SIO_MULTI_ID) {
                if (OWN_RANK == 0) {
                  COUNT_UP(SCORE(i).wins);
                } else {
                  COUNT_UP(SCORE(i).draws);
                }
              }
            }
          }

          if (OWN_RANK == 0) {
            message->result = RESULT_DRAWN;
            COUNT_UP(gLoadedSaveGame.unk427);
          } else {
            message->result = RESULT_LOST;
            COUNT_UP(gLoadedSaveGame.unk426);
          }
        }
      } else {
        // a race of three or four, each with a place
        for (unranked = 0, i = 0; i < message->players; i++) {
          if (RANK(i) == RANK_NONE) unranked++;
        }

        if (unranked == message->players) {
          for (i = 0; i < message->players; i++) {
            message->words[i] = 4;
            message->chao[i] = 4;
          }
        } else {
          for (i = 0; i < message->players; i++) {
            switch (RANK(i)) {
              case 0:
                message->words[i] = 7;
                message->chao[i] = 2;
                break;
              case 1:
                message->words[i] = 8;
                message->chao[i] = 4;
                break;
              case 2:
                message->words[i] = 9;
                // three players: an exclusive or, as the compiler otherwise keeps the 3 it compared with
                if ((message->players ^ 3) == 0) {
                  message->chao[i] = 3;
                } else {
                  message->chao[i] = 4;
                }
                break;
              case 3:
                message->words[i] = 10;
                message->chao[i] = 3;
                break;
              case 4:
                message->words[i] = 3;
                message->chao[i] = 3;
                break;
              case 5:
                message->words[i] = 3;
                message->chao[i] = 3;
                break;
            }

            if (i != SIO_MULTI_ID) {
              if (OWN_RANK < RANK(i)) {
                COUNT_UP(SCORE(i).wins);
              } else if (OWN_RANK == RANK(i)) {
                COUNT_UP(SCORE(i).draws);
              } else {
                COUNT_UP(SCORE(i).losses);
              }
            }
          }
        }

        if (OWN_RANK == 0) {
          message->result = RESULT_WON;
          COUNT_UP(gLoadedSaveGame.unk425);
        } else if (OWN_RANK != RANK_NONE || unranked != message->players) {
          message->result = RESULT_LOST;
          COUNT_UP(gLoadedSaveGame.unk426);
        } else {
          message->result = RESULT_DRAWN;
          COUNT_UP(gLoadedSaveGame.unk427);
        }
      }
      break;
    case CHAO_LINK_CLOSED:
      for (i = 0; i < message->players; i++) {
        message->words[i] = 5;
        message->chao[i] = 5;
      }
      break;
  }
}

/** Task_ChaoMessageInit, 0x0803B540: the screen's first frame: each player's Chao and words made, a task each, and
 *  the names, then the strips start to come in. */
void Task_ChaoMessageInit(void) {
  struct Sprite *s;
  struct ChaoMessage *message;
  struct ChaoMessageSprite *picture;
  u8 i;

#ifndef MATCHING
  TIME(0x0803B540, 0x0803B552, gGameMode <= 1 ? 0x0803B5E7u : 0x0803B555u, IW);
  if (gGameMode > 1) TIME_LINK(0x0803B554, 0x0803B5D0, 0x0803B5E4, 0x0803B5E6);
#endif
  CHECK_LINK();

  message = TASK_DATA(gCurTask);
#ifndef MATCHING
  TIME(0x0803B5E6, 0x0803B5FE, message->players != 0 ? 0x0803B603u : 0x0803B601u, IW, IW, IW);
  if (message->players == 0) TIME(0x0803B600, 0x0803B600, 0x0803B745u);
  else TIME(0x0803B602, 0x0803B608, 0x0803B60Bu);
#endif
  for (i = 0; i < message->players; i++) {
    TIME(0x0803B60A, 0x0803B61A, 0x08001589u);
    picture = TASK_DATA(TaskCreate(CODE(Task_803C130), sizeof(struct ChaoMessageSprite), 0x2100, 0,
                                   CODE(TaskDestructor_803C184)));
    picture->x = 45;
    picture->y = i * STRIP_HEIGHT + 2;
    picture->player = i;

    s = &picture->s;
    TIME(0x0803B61C, 0x0803B63E, 0x08006B55u, IW, IW, IW, IW);
    s->graphics.dest = VramMalloc(40);
    s->graphics.anim = ANIM_CHAO;
    s->variant = message->chao[i];
    s->oamFlags = SPRITE_OAM_ORDER(16);
    s->graphics.size = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x3000;

    TIME(0x0803B640, 0x0803B694, 0x08001589u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    picture = TASK_DATA(TaskCreate(CODE(Task_803C130), sizeof(struct ChaoMessageSprite), 0x2100, 0,
                                   CODE(TaskDestructor_803C184)));
    picture->x = 169;
    picture->y = i * STRIP_HEIGHT + 20;
    picture->player = i;

    s = &picture->s;
    TIME(0x0803B696, 0x0803B6B2, 0x08006B55u, IW, IW, IW, IW);
    s->graphics.dest = VramMalloc(26);
#ifndef MATCHING
    TIME(0x0803B6B4, 0x0803B6BC, gLoadedSaveGame.uiLanguage != 0 ? 0x0803B6F1u : 0x0803B6BFu, IW, IW);
    if (gLoadedSaveGame.uiLanguage == 0) TIME(0x0803B6BE, 0x0803B6C0, 0x0803B6F3u);
    else TIME(0x0803B6F0, 0x0803B6F0, 0x0803B6F3u);
#endif
    if (gLoadedSaveGame.uiLanguage == 0) {
      s->graphics.anim = ANIM_WORDS_JAPANESE;
    } else {
      s->graphics.anim = ANIM_WORDS_ENGLISH;
    }
    s->variant = message->words[i];
    s->oamFlags = SPRITE_OAM_ORDER(16);
    s->graphics.size = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x3000;
#ifndef MATCHING
    TIME(0x0803B6F2, 0x0803B740, i + 1 >= message->players ? 0x0803B745u : 0x0803B743u, IW, IW, IW, IW, IW, IW, IW, IW,
         IW, IW, IW, IW, IW);
    if (i + 1 < message->players) TIME(0x0803B742, 0x0803B742, 0x0803B60Bu);
#endif
  }

  TIME(0x0803B744, 0x0803B746, 0x080535C9u);
  sub_80535FC();
  TIME(0x0803B748, 0x0803B74A, 0x0803BE89u);
  sub_803BEB8();
  message->frame = 0;
  gCurTask->main = CODE(Task_803B7AC);
  TIME(0x0803B74C, 0x0803B75E, 0x08099845u, IW, IW, IW);
  CALL(gCurTask->main)();
  TIME(0x0803B760, 0x0803B76E, BACK);
}

/** Task_803B7AC, 0x0803B77C: the strips coming in from both sides, each a few frames after the one above, as the
 *  screen fades in. */
void Task_803B7AC(void) {
  struct ChaoMessage *message;
  u8 inPlace = 0;

#ifndef MATCHING
  TIME(0x0803B77C, 0x0803B786, gGameMode <= 1 ? 0x0803B81Bu : 0x0803B789u, IW);
  if (gGameMode > 1) TIME_LINK(0x0803B788, 0x0803B804, 0x0803B818, 0x0803B81A);
#endif
  CHECK_LINK();

  message = TASK_DATA(gCurTask);
  message->frame++;
#ifndef MATCHING
  TIME(0x0803B81A, 0x0803B838, message->players == 2 ? 0x0803B89Du : 0x0803B83Bu, IW, IW, IW, IW, IW);
  if (message->players != 2) TIME(0x0803B83A, 0x0803B83C, message->players <= 2 ? 0x0803B8E7u : 0x0803B83Fu);
  if (message->players > 2) TIME(0x0803B83E, 0x0803B840, message->players == 3 ? 0x0803B877u : 0x0803B843u);
  if (message->players > 3) TIME(0x0803B842, 0x0803B844, message->players != 4 ? 0x0803B8E7u : 0x0803B847u);
#endif

  switch (message->players) {
    case 0:
      break;
    case 4:
      TIME(0x0803B846, 0x0803B84C, message->frame <= 15 ? 0x0803B877u : 0x0803B84Fu);
      if (message->frame >= 16) {
        TIME(0x0803B84E, 0x0803B85A, message->x[3] == 0 ? 0x0803B871u : 0x0803B85Du, IW, IW);
        if (message->x[3] != 0) {
          TIME(0x0803B85C, 0x0803B862, 0x0803B877u, IW);
          message->x[3] -= STRIP_SPEED;
        } else {
          TIME(0x0803B870, 0x0803B874, 0x0803B877u);
          inPlace++;
        }
      }
      // and the third's
    case 3:
      TIME(0x0803B876, 0x0803B87E, message->frame <= 10 ? 0x0803B89Du : 0x0803B881u, IW);
      if (message->frame > 10) {
        TIME(0x0803B880, 0x0803B88C, message->x[2] == 0 ? 0x0803B897u : 0x0803B88Fu, IW, IW);
        if (message->x[2] != 0) {
          TIME(0x0803B88E, 0x0803B894, 0x0803B89Du, IW);
          message->x[2] += STRIP_SPEED;
        } else {
          TIME(0x0803B896, 0x0803B89A, 0x0803B89Du);
          inPlace++;
        }
      }
      // and the first two's
    case 2:
      TIME(0x0803B89C, 0x0803B8A6, message->frame <= 5 ? 0x0803B8C5u : 0x0803B8A9u, IW);
      if (message->frame > 5) {
        TIME(0x0803B8A8, 0x0803B8B4, message->x[1] == 0 ? 0x0803B8BFu : 0x0803B8B7u, IW, IW);
        if (message->x[1] != 0) {
          TIME(0x0803B8B6, 0x0803B8BC, 0x0803B8C5u, IW);
          message->x[1] -= STRIP_SPEED;
        } else {
          TIME(0x0803B8BE, 0x0803B8C2, 0x0803B8C5u);
          inPlace++;
        }
      }
      TIME(0x0803B8C4, 0x0803B8C8, message->frame == 0 ? 0x0803B8E7u : 0x0803B8CBu, IW);
      if (message->frame != 0) {
        TIME(0x0803B8CA, 0x0803B8D6, message->x[0] == 0 ? 0x0803B8E1u : 0x0803B8D9u, IW, IW);
        if (message->x[0] != 0) {
          TIME(0x0803B8D8, 0x0803B8DE, 0x0803B8E7u, IW);
          message->x[0] += STRIP_SPEED;
        } else {
          TIME(0x0803B8E0, 0x0803B8E4, 0x0803B8E7u);
          inPlace++;
        }
      }
      break;
  }

#ifndef MATCHING
  TIME(0x0803B8E6, 0x0803B8EE, inPlace != message->players ? 0x0803B8F7u : 0x0803B8F1u, IW);
  if (inPlace == message->players) TIME(0x0803B8F0, 0x0803B8F4, 0x0803B8F7u, IW, IW);
#endif
  if (inPlace == message->players) gCurTask->main = CODE(sub_803B944);
#ifndef MATCHING
  TIME(0x0803B8F6, 0x0803B8FC, gBldRegs.bldY == 0 ? 0x0803B903u : 0x0803B8FFu, IW);
  if (gBldRegs.bldY != 0) TIME(0x0803B8FE, 0x0803B900, 0x0803B903u, IW);
#endif
  if (gBldRegs.bldY != 0) gBldRegs.bldY -= 1;
  TIME(0x0803B902, 0x0803B904, 0x0803BDDDu);
  sub_803BE0C();
  TIME(0x0803B906, 0x0803B90A, BACK);
}

/** sub_803B944, 0x0803B914: the strips in place, with a sound for what the Chao say: four seconds, or after a round
 *  half a minute at most, until A is pressed here or on another console. */
void sub_803B944(void) {
  struct ChaoMessage *message;
  u8 done = FALSE;
  u32 i;

#ifndef MATCHING
  TIME(0x0803B914, 0x0803B91E, gGameMode <= 1 ? 0x0803B9B3u : 0x0803B921u, IW);
  if (gGameMode > 1) TIME_LINK(0x0803B920, 0x0803B99C, 0x0803B9B0, 0x0803B9B2);
#endif
  CHECK_LINK();

  message = TASK_DATA(gCurTask);

  TIME(0x0803B9B2, 0x0803B9C8, message->mode == CHAO_RESULTS ? 0x0803BA0Du : 0x0803B9CBu, IW, IW, IW);
  if (message->mode != CHAO_RESULTS) {
    TIME(0x0803B9CA, 0x0803B9DA, (u16)(message->frame + 1) < 240 ? 0x0803B9E5u : 0x0803B9DDu, IW, IW);
    if (++message->frame >= 240) {
      TIME(0x0803B9DC, 0x0803B9E2, 0x0803B9E5u, IW, IW);
      gCurTask->main = CODE(sub_803BAD4);
      message->frame = 0;
    }

    TIME(0x0803B9E4, 0x0803B9E8, message->frame != 45 ? 0x0803BA9Bu : 0x0803B9EBu, IW);
    if (message->frame == 45) {
      TIME(0x0803B9EA, 0x0803B9EE, message->mode != CHAO_RECORDS ? 0x0803BA05u : 0x0803B9F1u, IW);
      if (message->mode == CHAO_RECORDS) {
        TIME(0x0803B9F0, 0x0803B9F4, 0x080977E5u);
        m4aSongNumStart(SE_CHAO_RECORDS);
        TIME(0x0803B9F6, 0x0803B9F6, 0x0803BA9Bu);
      } else {
        TIME(0x0803BA04, 0x0803BA08, 0x080977E5u);
        m4aSongNumStart(SE_CHAO_CLOSED);
        TIME(0x0803BA0A, 0x0803BA0A, 0x0803BA9Bu);
      }
    }
  } else {
    ++message->frame;

    TIME(0x0803BA0C, 0x0803BA1C, 0x0803BA1Fu, IW, IW);
    for (i = 0; i < MAX_PLAYERS; i++) {
#ifndef MATCHING
      TIME(0x0803BA1E, 0x0803BA22, gSioRecv[i].menu.kind != PACKET_RESULTS_DONE ? 0x0803BA27u : 0x0803BA25u, IW);
      if (gSioRecv[i].menu.kind == PACKET_RESULTS_DONE) TIME(0x0803BA24, 0x0803BA24, 0x0803BA27u);
#endif
      if (gSioRecv[i].menu.kind == PACKET_RESULTS_DONE) done = TRUE;
      TIME(0x0803BA26, 0x0803BA2C, i + 1 < MAX_PLAYERS ? 0x0803BA1Fu : 0x0803BA2Fu);
    }
#ifndef MATCHING
    TIME(0x0803BA2E, 0x0803BA36, A_BUTTON & gPressedKeys ? 0x0803BA45u : 0x0803BA39u, IW);
    if (!(A_BUTTON & gPressedKeys)) TIME(0x0803BA38, 0x0803BA3E, message->frame > 1799 ? 0x0803BA45u : 0x0803BA41u, IW);
    if (!(A_BUTTON & gPressedKeys) && message->frame <= 1799) TIME(0x0803BA40, 0x0803BA42, !done ? 0x0803BA59u :
                                                                   0x0803BA45u);
#endif

    if ((A_BUTTON & gPressedKeys) || message->frame > 1799 || done) {
      gCurTask->main = CODE(sub_803BAD4);
      message->frame = 0;
#ifndef MATCHING
      TIME(0x0803BA44, 0x0803BA50, done ? 0x0803BA59u : 0x0803BA53u, IW, IW, IW);
      if (!done) TIME(0x0803BA52, 0x0803BA56, 0x0803BA59u, IW);
#endif
      if (!done) gSioSend.menu.kind = PACKET_RESULTS_DONE;
    }

    TIME(0x0803BA58, 0x0803BA5C, message->frame != 45 ? 0x0803BA9Bu : 0x0803BA5Fu, IW);
    if (message->frame == 45) {
      TIME(0x0803BA5E, 0x0803BA66, message->result != RESULT_WON ? 0x0803BA89u : 0x0803BA69u, IW);
      if (message->result == RESULT_WON) {
        TIME(0x0803BA68, 0x0803BA6C, 0x080977E5u);
        m4aSongNumStart(SE_CHAO_WON);
        TIME(0x0803BA6E, 0x0803BA6E, 0x0803BA9Bu);
      } else if (message->result == RESULT_LOST) {
        TIME(0x0803BA88, 0x0803BA8A, 0x0803BA8Du);
        TIME(0x0803BA8C, 0x0803BA90, 0x080977E5u);
        m4aSongNumStart(SE_CHAO_LOST);
        TIME(0x0803BA92, 0x0803BA92, 0x0803BA9Bu);
      } else {
        TIME(0x0803BA88, 0x0803BA8A, 0x0803BA95u);
        TIME(0x0803BA94, 0x0803BA98, 0x080977E5u);
        m4aSongNumStart(SE_CHAO_DRAWN);
      }
    }
  }

  TIME(0x0803BA9A, 0x0803BA9C, 0x0803BDDDu);
  sub_803BE0C();
  TIME(0x0803BA9E, 0x0803BAA2, BACK);
}

/** sub_803BAD4, 0x0803BAA4: the strips going back out the way they came, from the last to the first. */
void sub_803BAD4(void) {
  struct ChaoMessage *message;
  u8 away = 0;

#ifndef MATCHING
  TIME(0x0803BAA4, 0x0803BAAE, gGameMode <= 1 ? 0x0803BB43u : 0x0803BAB1u, IW);
  if (gGameMode > 1) TIME_LINK(0x0803BAB0, 0x0803BB2C, 0x0803BB40, 0x0803BB42);
#endif
  CHECK_LINK();

  message = TASK_DATA(gCurTask);
  message->frame++;

#ifndef MATCHING
  TIME(0x0803BB42, 0x0803BB60, message->players == 2 ? 0x0803BBC9u : 0x0803BB63u, IW, IW, IW, IW, IW);
  if (message->players != 2) TIME(0x0803BB62, 0x0803BB64, message->players <= 2 ? 0x0803BC17u : 0x0803BB67u);
  if (message->players > 2) TIME(0x0803BB66, 0x0803BB68, message->players == 3 ? 0x0803BB9Fu : 0x0803BB6Bu);
  if (message->players > 3) TIME(0x0803BB6A, 0x0803BB6C, message->players != 4 ? 0x0803BC17u : 0x0803BB6Fu);
#endif
  switch (message->players) {
    case 0:
      break;
    case 4:
      TIME(0x0803BB6E, 0x0803BB72, message->frame == 0 ? 0x0803BB9Fu : 0x0803BB75u);
      if (message->frame != 0) {
        TIME(0x0803BB74, 0x0803BB80, message->x[3] == STRIP_AWAY ? 0x0803BB99u : 0x0803BB83u, IW, IW);
        if (message->x[3] != STRIP_AWAY) {
          TIME(0x0803BB82, 0x0803BB88, 0x0803BB9Fu, IW);
          message->x[3] += STRIP_SPEED;
        } else {
          TIME(0x0803BB98, 0x0803BB9C, 0x0803BB9Fu);
          away++;
        }
      }
      // and the third's
    case 3:
      TIME(0x0803BB9E, 0x0803BBA6, message->frame <= 5 ? 0x0803BBC9u : 0x0803BBA9u, IW);
      if (message->frame > 5) {
        TIME(0x0803BBA8, 0x0803BBB8, message->x[2] == -STRIP_AWAY ? 0x0803BBC3u : 0x0803BBBBu, IW, IW);
        if (message->x[2] != -STRIP_AWAY) {
          TIME(0x0803BBBA, 0x0803BBC0, 0x0803BBC9u, IW);
          message->x[2] -= STRIP_SPEED;
        } else {
          TIME(0x0803BBC2, 0x0803BBC6, 0x0803BBC9u);
          away++;
        }
      }
      // and the first two's
    case 2:
      TIME(0x0803BBC8, 0x0803BBD2, message->frame <= 10 ? 0x0803BBF1u : 0x0803BBD5u, IW);
      if (message->frame > 10) {
        TIME(0x0803BBD4, 0x0803BBE0, message->x[1] == STRIP_AWAY ? 0x0803BBEBu : 0x0803BBE3u, IW, IW);
        if (message->x[1] != STRIP_AWAY) {
          TIME(0x0803BBE2, 0x0803BBE8, 0x0803BBF1u, IW);
          message->x[1] += STRIP_SPEED;
        } else {
          TIME(0x0803BBEA, 0x0803BBEE, 0x0803BBF1u);
          away++;
        }
      }
      TIME(0x0803BBF0, 0x0803BBF4, message->frame < 16 ? 0x0803BC17u : 0x0803BBF7u, IW);
      if (message->frame >= 16) {
        TIME(0x0803BBF6, 0x0803BC06, message->x[0] == -STRIP_AWAY ? 0x0803BC11u : 0x0803BC09u, IW, IW);
        if (message->x[0] != -STRIP_AWAY) {
          TIME(0x0803BC08, 0x0803BC0E, 0x0803BC17u, IW);
          message->x[0] -= STRIP_SPEED;
        } else {
          TIME(0x0803BC10, 0x0803BC14, 0x0803BC17u);
          away++;
        }
      }
      break;
  }

#ifndef MATCHING
  TIME(0x0803BC16, 0x0803BC1E, away != message->players ? 0x0803BC27u : 0x0803BC21u, IW);
  if (away == message->players) TIME(0x0803BC20, 0x0803BC24, 0x0803BC27u, IW, IW);
#endif
  if (away == message->players) gCurTask->main = CODE(sub_803BC64);
  TIME(0x0803BC26, 0x0803BC28, 0x0803BDDDu);
  sub_803BE0C();
  TIME(0x0803BC2A, 0x0803BC2E, BACK);
}

/** sub_803BC64, 0x0803BC34: the screen fading out, then what comes next: the round, the question whether to play
 *  again, once the save is written with the sound stopped and the interrupts held, or the title screen with the link
 *  closed. */
void sub_803BC64(void) {
  struct ChaoMessage *message = TASK_DATA(gCurTask);
  u32 mode;

  if ((0x1F & gBldRegs.bldY) < 0x10) {
    TIME(0x0803BC34, 0x0803BC4E, 0x0803BC51u, IW, IW, IW);
    TIME(0x0803BC50, 0x0803BC56, 0x0803BDDDu, IW);
    gBldRegs.bldY += 1;
    sub_803BE0C();
    TIME(0x0803BC58, 0x0803BC58, 0x0803BDC5u);
    TIME(0x0803BDC4, 0x0803BDD0, BACK);
    return;
  }

  TIME(0x0803BC34, 0x0803BC4E, 0x0803BC65, IW, IW, IW);
  mode = message->mode;
  TIME(0x0803BC64, 0x0803BC6E, 0x08001955, IW);

  TasksDestroyInPriorityRange(0, 0xFFFF);
  gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
  gBgSpritesCount = 0;
  gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;

  TIME(0x0803BC72, 0x0803BC8A, mode == CHAO_RECORDS ? 0x0803BC8D : 0x0803BCB1, IW, IW, IW, IW, IW);
  if (mode == CHAO_RECORDS) {
    TIME(0x0803BC8C, 0x0803BC8E, 0x080184EDu);
    sub_8018538();
    TIME(0x0803BC90, 0x0803BC90, 0x0803BDB9u);
  } else if (message->mode == CHAO_RESULTS) {
    u16 irqEnable, irqMasterEnable, dispStat;

    TIME(0x0803BCB0, 0x0803BCB6, 0x08097919, IW);
    m4aMPlayAllStop();
    TIME(0x0803BCBA, 0x0803BCBA, 0x08097DE9);
    m4aSoundVSyncOff();

    gFlags |= FLAGS_8000;
    irqEnable = REG_READ16(REG_IE);
    irqMasterEnable = REG_READ16(REG_IME);
    // (for the console's time: the instructions before DISPSTAT's read, whose H-blank bit the time decides)
    TIME(0x0803BCBE, 0x0803BCD6, 0x0803BCD9, IW, 0x04000200, 0x04000208);
    dispStat = REG_READ16(REG_DISPSTAT);
    REG_WRITE16(REG_IE, 0);
    REG_READ16(REG_IE);
    REG_WRITE16(REG_IME, 0);
    REG_READ16(REG_IME);
    REG_WRITE16(REG_DISPSTAT, 0);
    REG_READ16(REG_DISPSTAT);

    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    DMA_SLOW_STOP(0);
    DMA_SLOW_STOP(1);
    DMA_SLOW_STOP(2);
    DMA_SLOW_STOP(3);
    TIME(0x0803BCD8, 0x0803BD54, 0x08012D4D, 0x04000004, 0x04000200, 0x04000200, 0x04000208, 0x04000208, 0x04000004,
         0x04000004, IW, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA,
         0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6,
         0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2,
         0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE);
    WriteSaveGame();

    REG_WRITE16(REG_IE, irqEnable);
    REG_READ16(REG_IE);
    REG_WRITE16(REG_IME, irqMasterEnable);
    REG_READ16(REG_IME);
    REG_WRITE16(REG_DISPSTAT, dispStat);
    REG_READ16(REG_DISPSTAT);
    TIME(0x0803BD58, 0x0803BD6A, 0x08097E65, 0x04000200, 0x04000200, 0x04000208, 0x04000208, 0x04000004, 0x04000004);
    m4aSoundVSyncOn();
    gFlags &= ~FLAGS_8000;
    TIME(0x0803BD6E, 0x0803BD78, 0x0806ACA9, IW, IW);

    CreateMultiplayerContinueScreen();
    TIME(0x0803BD7C, 0x0803BD7C, 0x0803BDB9u);
  } else {
    TIME(0x0803BCB0, 0x0803BCB4, 0x0803BDA5u, IW);
    TIME(0x0803BDA4, 0x0803BDAA, 0x080070C1u, IW);
    gMultiSioEnabled = FALSE;
    MultiSioStop();
    TIME(0x0803BDAC, 0x0803BDB0, 0x08006C61u);
    MultiSioInit(0);
    TIME(0x0803BDB2, 0x0803BDB6, 0x0800D4E1u);
    CreateTitleScreen(1);
  }

  gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  TIME(0x0803BDB8, 0x0803BDC2, 0x0803BDC5u, IW, IW);
  TIME(0x0803BDC4, 0x0803BDD0, BACK);
}

/** sub_803BE0C, 0x0803BDDC: how far the background is moved at each line of the screen: each strip by as much as it's
 *  away, and nothing of it above the first or below the last. */
void sub_803BE0C(void) {
  s16 y;
  u32 i;
  struct ChaoMessage *message = TASK_DATA(gCurTask);

  y = message->top;
#ifndef MATCHING
  TIME(0x0803BDDC, 0x0803BDF8, message->top == 0 ? 0x0803BE0Bu : 0x0803BDFBu, IW, IW, IW, IW);
  if (message->top != 0) TIME(0x0803BDFA, 0x0803BE08, 0x0800681Du);
#endif
  if (message->top != 0) sub_80078D4(0, 0, y, DISPLAY_WIDTH, 0);
#ifndef MATCHING
  TIME(0x0803BE0A, 0x0803BE14, 0 >= message->players ? 0x0803BE59u : 0x0803BE17u, IW);
  if (0 < message->players) TIME(0x0803BE16, 0x0803BE16, 0x0803BE19u);
#endif

  for (i = 0; i < message->players; i++) {
    u32 mask = 0x1FF;
#ifndef MATCHING
    TIME(0x0803BE18, 0x0803BE4A, 0x0800681Du, IW, IW);
#endif
#ifdef MATCHING
    sub_80078D4(0, y, y += STRIP_HEIGHT, ~message->x[i] & mask, -message->top);
#else
    sub_80078D4(0, y, y + STRIP_HEIGHT, ~message->x[i] & mask, -message->top);
    y += STRIP_HEIGHT;
    TIME(0x0803BE4C, 0x0803BE56, i + 1 < message->players ? 0x0803BE19u : 0x0803BE59u, IW);
#endif
  }

#ifndef MATCHING
  TIME(0x0803BE58, 0x0803BE5E, y >= DISPLAY_HEIGHT ? 0x0803BE71u : 0x0803BE61u);
  if (y < DISPLAY_HEIGHT) TIME(0x0803BE60, 0x0803BE6E, 0x0800681Du);
#endif
  if (y < DISPLAY_HEIGHT) sub_80078D4(0, y, DISPLAY_HEIGHT, DISPLAY_WIDTH, 0);
  TIME(0x0803BE70, 0x0803BE76, BACK);
}

/** sub_803BEB8, 0x0803BE88: the names' task made, with the letters' tiles and a line for each player. */
void sub_803BEB8(void) {
  struct Strc_80528AC gfx;
  struct ChaoMessageNames *names;
  u8 i;

  names = TASK_DATA(TaskCreate(CODE(sub_803BFE8), sizeof(struct ChaoMessageNames), 0x2200, 0,
                               CODE(TaskDestructor_803C198)));
  gfx.uiGfxID = UIGFX_LETTERS;
  gfx.unk2B = 1;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[UIGFX_LETTER_COLOURS].palette;
  gfx.vramC = VramMalloc(LETTER_TILES);
  gfx.tilesSize = LETTER_TILES * 32;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 1;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  names->tiles = gfx.vramC;
  names->x = 10;
  names->y = 20;

  for (i = 0; i < MAX_PLAYERS; i++) {
    struct GameOverB *line = &names->lines[i];
    line->qUnkA = 10;
    line->unkC = 20;
    line->unkE = 1;
    line->unk10 = 1;
    line->unk12 = 1;
    line->unk16 = 1;
    line->unk8 = 0;
  }
}

/** sub_803BFE8, 0x0803BFB8: each player's name on their strip, a letter at a time: this console's own from its save,
 *  and the others' from the players the save remembers. */
void sub_803BFE8(void) {
  struct ChaoMessageNames *names = TASK_DATA(gCurTask);
  struct ChaoMessage *message = TASK_DATA(TASK_PARENT(gCurTask));
  u8 letter;
  u8 i;

#ifndef MATCHING
  TIME(0x0803BFB8, 0x0803BFE2, 0 < message->players ? 0x0803BFE7u : 0x0803BFE5u, IW, IW, IW, IW, IW);
  if (0 < message->players) TIME(0x0803BFE6, 0x0803C006, 0x0803C009u);
  else TIME(0x0803BFE4, 0x0803BFE4, 0x0803C0EDu);
#endif
  for (i = 0; i < message->players; i++) {
    TIME(0x0803C008, 0x0803C022, 0x0803C025u);
    for (letter = 0; letter < NUM_NAME_LETTERS; letter++) {
      struct GameOverB *line = &names->lines[i];
      line->qUnkA = message->x[i] + names->x + letter * 8;
      line->unkC = message->top + i * STRIP_HEIGHT + names->y;

      TIME(0x0803C024, 0x0803C05A, SIO_MULTI_ID != i ? 0x0803C09Du : 0x0803C05Du, IW, IW, IW, IW, IW, IW, 0x04000128u);
      if (SIO_MULTI_ID == i) {
#ifndef MATCHING
        TIME(0x0803C05C, 0x0803C06A, !LETTER_HANGS(gLoadedSaveGame.playerName[letter]) ? 0x0803C073u : 0x0803C06Du, IW);
        if (LETTER_HANGS(gLoadedSaveGame.playerName[letter])) TIME(0x0803C06C, 0x0803C070, 0x0803C073u, IW);
#endif
        if (LETTER_HANGS(gLoadedSaveGame.playerName[letter])) line->unkC += 8;
        TIME(0x0803C072, 0x0803C078, 0x08052F45u);
        sub_8052F78((const char *)&gLoadedSaveGame.playerName[letter], line);
        TIME(0x0803C07A, 0x0803C07A, 0x0803C0D5u);
      } else {
#ifndef MATCHING
        TIME(0x0803C09C, 0x0803C0BE, !LETTER_HANGS(SCORE(i).playerName[letter]) ? 0x0803C0C7u : 0x0803C0C1u, IW, IW);
        if (LETTER_HANGS(SCORE(i).playerName[letter])) TIME(0x0803C0C0, 0x0803C0C4, 0x0803C0C7u, IW);
#endif
        if (LETTER_HANGS(SCORE(i).playerName[letter])) line->unkC += 8;
        TIME(0x0803C0C6, 0x0803C0D2, 0x08052F45u, IW);
        sub_8052F78((const char *)&SCORE(i).playerName[letter], line);
      }
      TIME(0x0803C0D4, 0x0803C0DC, letter + 1 < NUM_NAME_LETTERS ? 0x0803C025u : 0x0803C0DFu);
    }
    TIME(0x0803C0DE, 0x0803C0EA, i + 1 < message->players ? 0x0803C009u : 0x0803C0EDu, IW);
  }
  TIME(0x0803C0EC, 0x0803C0FA, BACK);
}

/** Task_803C130, 0x0803C100: a Chao or its words, drawn on its strip as far as that has come. */
void Task_803C130(void) {
  struct ChaoMessageSprite *picture = TASK_DATA(gCurTask);
  struct Sprite *s = &picture->s;
  struct ChaoMessage *message = TASK_DATA(TASK_PARENT(gCurTask));

  s->x = picture->x + message->x[picture->player];
  s->y = picture->y + message->top;
  TIME(0x0803C100, 0x0803C13A, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x0803C13C, 0x0803C140, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0803C142, 0x0803C146, BACK);
}

/** TaskDestructor_803C184, 0x0803C154: the picture's tiles freed. */
void TaskDestructor_803C184(struct Task *t) {
  struct ChaoMessageSprite *picture = TASK_DATA(t);
  VramFree(picture->s.graphics.dest);
}

/** TaskDestructor_803C198, 0x0803C168: the letters' tiles freed. */
void TaskDestructor_803C198(struct Task *t) {
  struct ChaoMessageNames *names = TASK_DATA(t);
  VramFree(names->tiles);
}
