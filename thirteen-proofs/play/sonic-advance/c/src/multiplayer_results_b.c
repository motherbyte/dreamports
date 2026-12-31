// The word over a player's head once their round of a multiplayer game is over: won, lost, a draw, or their place.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "multiplayer.h"
#include "task.h"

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
  struct Task *t = TaskCreate(CODE(Task_FinishResult), sizeof(struct FinishResult), 0x2010, 0, CODE(TaskDestructor_FinishResult));
  struct FinishResult *finish = TASK_DATA(t);
  struct Task **player = &gMultiplayerPlayerTasks[0];
  struct Sprite *s;

  for (; i < MAX_PLAYERS; i++) {
    if (*player == NULL) {
      break;
    } else {
      player++;
    }
  }

  if (count < RESULT_NONE) {
    gMultiplayerRanks[sioId] = count;
  } else {
    gMultiplayerRanks[sioId] = i - 1;
  }

  finish->player = sioId;
  finish->result = count;

  s = &finish->s;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_RESULT;

  if (count == RESULT_TIME_OVER) {
    s->variant = PICTURE_LOST;
    s->graphics.dest = VramMalloc(12);
  } else if (count == RESULT_DRAW) {
    s->variant = PICTURE_DRAW;
    s->graphics.dest = VramMalloc(12);
  } else if (i == 2 || gGameMode == GAME_MODE_CHAO_HUNT || gGameMode == GAME_MODE_MULTI_PLAYER
             || gGameMode == GAME_MODE_TEAM_PLAY) {
    s->variant = count;
    s->graphics.dest = VramMalloc(12);
  } else {
    s->variant = count + PICTURE_PLACES;
    s->graphics.dest = VramMalloc(8);
  }

  s->prevVariant = -1;
  s->oamFlags = SPRITE_OAM_ORDER(0);
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(0);
  UpdateSpriteAnimation(s);
}

/** Task_FinishResult, 0x08019CD4: the word kept 32 pixels over its player, or under them while the stage is upside down. */
void Task_FinishResult(void) {
  struct FinishResult *finish = TASK_DATA(gCurTask);
  struct Sprite *s = &finish->s;
  struct MpPlayer *mpp = TASK_DATA(gMultiplayerPlayerTasks[finish->player]);

  s->x = mpp->x - gStageCamera.x;

  if (!GRAVITY_IS_INVERTED) {
    s->y = mpp->y - gStageCamera.y - 32;
  } else {
    s->y = mpp->y - gStageCamera.y + 32;
  }

  DisplaySprite(s);
}

/** TaskDestructor_FinishResult, 0x08019D58: the word's tiles given back. */
void TaskDestructor_FinishResult(struct Task *t) {
  struct FinishResult *finish = TASK_DATA(t);
  struct Sprite *s = &finish->s;

  VramFree(s->graphics.dest);
}
