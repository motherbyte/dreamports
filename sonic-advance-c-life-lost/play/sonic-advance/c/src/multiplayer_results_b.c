// The word over a player's head once their round of a multiplayer game is over: won, lost, a draw, or their place.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "multiplayer.h"
#include "task.h"
#include "time.h"

void Task_FinishResult(void);
void TaskDestructor_FinishResult(struct Task *t);
void CreateMultiplayerFinishResult(u8 sioId, u8 count);

#define GAME_MODE_MULTI_PLAYER 3
#define GAME_MODE_CHAO_HUNT 4
#define GAME_MODE_TEAM_PLAY 5
#define GRAVITY_IS_INVERTED (gStageFlags & 0x80)
#define ANIM_RESULT 902
// the words that don't depend on how many have finished: a draw, and a loss as time ran out
#define RESULT_DRAW 4
#define RESULT_TIME_OVER 5
#define RESULT_NONE 6
// the pictures of the animation: won, lost, a draw, then first to fourth
#define PICTURE_LOST 1
#define PICTURE_DRAW 2
#define PICTURE_PLACES 3

/** The word's task: its sprite, whose it is, and what it says. */
struct FinishResult {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 player;
  /* 0x31 */ u8 result;
};

/** CreateMultiplayerFinishResult, 0x08019BD0: the word over player `sioId`, kept as their place in the round too: won
 *  or lost between two players and in the games of points, else first to fourth. */
void CreateMultiplayerFinishResult(u8 sioId, u8 count) {
  u32 i = 0;
#ifndef MATCHING
  TIME(0x08019BD0, 0x08019BEC, 0x08001589u);
#endif
  struct Task *t = TaskCreate(CODE(Task_FinishResult), sizeof(struct FinishResult), 0x2010, 0, CODE(TaskDestructor_FinishResult));
  struct FinishResult *finish = TASK_DATA(t);
  struct Task **player = &gMultiplayerPlayerTasks[0];
  struct Sprite *s;

  TIME(0x08019BEE, 0x08019BF8, 0x08019C15u, IW);
  for (; i < MAX_PLAYERS; i++) {
    TIME(0x08019C14, 0x08019C18, *player != NULL ? 0x08019C0Du : 0x08019C1Bu, IW);
    if (*player == NULL) {
      break;
    } else {
      player++;
      TIME(0x08019C0C, 0x08019C12, i + 1 > 3 ? 0x08019C1Bu : 0x08019C15u);
    }
  }

  TIME(0x08019C1A, 0x08019C1C, count > 5 ? 0x08019C2Du : 0x08019C1Fu);
  if (count < RESULT_NONE) {
    TIME(0x08019C1E, 0x08019C24, 0x08019C35u, IW);
    gMultiplayerRanks[sioId] = count;
  } else {
    TIME(0x08019C2C, 0x08019C32, 0x08019C35u, IW);
    gMultiplayerRanks[sioId] = i - 1;
  }

  finish->player = sioId;
  finish->result = count;

  s = &finish->s;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_RESULT;

#ifndef MATCHING
  TIME(0x08019C34, 0x08019C4A, count != RESULT_TIME_OVER ? 0x08019C61u : 0x08019C4Du, IW, IW, IW, IW);
  if (count != RESULT_TIME_OVER) TIME(0x08019C60, 0x08019C62, count != RESULT_DRAW ? 0x08019C71u : 0x08019C65u);
#endif
  if (count == RESULT_TIME_OVER) {
    TIME(0x08019C4C, 0x08019C56, 0x08019C9Fu, IW);
    TIME(0x08019C9E, 0x08019CA0, 0x08006B55u);
    s->variant = PICTURE_LOST;
    s->graphics.dest = VramMalloc(12);
  } else if (count == RESULT_DRAW) {
    TIME(0x08019C64, 0x08019C6E, 0x08019C9Fu, IW);
    TIME(0x08019C9E, 0x08019CA0, 0x08006B55u);
    s->variant = PICTURE_DRAW;
    s->graphics.dest = VramMalloc(12);
  } else if (i == 2 || gGameMode == GAME_MODE_CHAO_HUNT || gGameMode == GAME_MODE_MULTI_PLAYER
             || gGameMode == GAME_MODE_TEAM_PLAY) {
#ifndef MATCHING
    TIME(0x08019C70, 0x08019C72, i == 2 ? 0x08019C85u : 0x08019C75u);
    if (i != 2) TIME(0x08019C74, 0x08019C7A, gGameMode == GAME_MODE_CHAO_HUNT ? 0x08019C85u : 0x08019C7Du, IW);
    if (i != 2 && gGameMode != GAME_MODE_CHAO_HUNT) TIME(0x08019C7C, 0x08019C7E, gGameMode == GAME_MODE_MULTI_PLAYER ?
                                                         0x08019C85u : 0x08019C81u);
    if (i != 2 && gGameMode == GAME_MODE_TEAM_PLAY) TIME(0x08019C80, 0x08019C82, 0x08019C85u);
    TIME(0x08019C84, 0x08019C8C, 0x08019C9Fu, IW);
    TIME(0x08019C9E, 0x08019CA0, 0x08006B55u);
#endif
    s->variant = count;
    s->graphics.dest = VramMalloc(12);
  } else {
    TIME(0x08019C70, 0x08019C72, 0x08019C75u);
    TIME(0x08019C74, 0x08019C7A, 0x08019C7Du, IW);
    TIME(0x08019C7C, 0x08019C7E, 0x08019C81u);
    TIME(0x08019C80, 0x08019C82, 0x08019C95u);
    TIME(0x08019C94, 0x08019C9C, 0x08019C9Fu, IW);
    TIME(0x08019C9E, 0x08019CA0, 0x08006B55u);
    s->variant = count + PICTURE_PLACES;
    s->graphics.dest = VramMalloc(8);
  }

  s->prevVariant = -1;
  s->oamFlags = SPRITE_OAM_ORDER(0);
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(0);
  TIME(0x08019CA2, 0x08019CC8, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x08019CCA, 0x08019CD0, BACK);
}

/** Task_FinishResult, 0x08019CD4: the word kept 32 pixels over its player, or under them while the stage is upside down. */
void Task_FinishResult(void) {
  struct FinishResult *finish = TASK_DATA(gCurTask);
  struct Sprite *s = &finish->s;
  struct MpPlayer *mpp = TASK_DATA(gMultiplayerPlayerTasks[finish->player]);

  s->x = mpp->x - gStageCamera.x;

  TIME(0x08019CD4, 0x08019D0A, GRAVITY_IS_INVERTED ? 0x08019D39u : 0x08019D0Du, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  if (!GRAVITY_IS_INVERTED) {
    TIME(0x08019D0C, 0x08019D18, 0x08019D45u, IW, IW);
    s->y = mpp->y - gStageCamera.y - 32;
  } else {
    TIME(0x08019D38, 0x08019D42, 0x08019D45u, IW, IW);
    s->y = mpp->y - gStageCamera.y + 32;
  }

  TIME(0x08019D44, 0x08019D4A, 0x08004159u, IW);
  DisplaySprite(s);
  TIME(0x08019D4C, 0x08019D50, BACK);
}

/** TaskDestructor_FinishResult, 0x08019D58: the word's tiles given back. */
void TaskDestructor_FinishResult(struct Task *t) {
  struct FinishResult *finish = TASK_DATA(t);
  struct Sprite *s = &finish->s;

  TIME(0x08019D58, 0x08019D66, 0x08006C35u, IW, IW);
  VramFree(s->graphics.dest);
  TIME(0x08019D68, 0x08019D6A, BACK);
}
