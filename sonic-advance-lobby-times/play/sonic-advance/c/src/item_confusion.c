// The confusion one player of a multiplayer game sends another, drawn around the one it reached.
#include "core.h"
#include "item_tasks.h"
#include "malloc.h"
#include "mp_player.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "time_calls.h"
#include "time_item_confusion.h"

#define ANIM_CONFUSION 794
#define TILES_CONFUSION 8
#define gStageTime gUnknown_03005120

/** An item's task: its sprite, and which player carries it. */
struct ItemTask {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 playerId;
  /* 0x31 */ u8 filler31[7];
};

void Task_Item_Confusion(void);

/** CreateItemTask_Confusion, 0x0804B794: the task of the confusion around a player. */
struct Task *CreateItemTask_Confusion(s8 playerId) {
  struct Task *t = TaskCreate(CODE(Task_Item_Confusion), sizeof(struct ItemTask), 0x4001, 0, CODE(TaskDestructor_ItemTasks));
  struct ItemTask *item = TASK_DATA(t);

  item->playerId = playerId;

  {
    struct ItemTask *item2 = TASK_DATA(t);
    struct Sprite *s = &item2->s;

    s->graphics.dest = VramMalloc(TILES_CONFUSION);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_CONFUSION;
    s->variant = 0;
    s->prevVariant = 0xFF;
    s->oamFlags = SPRITE_OAM_ORDER(8);
    s->qAnimDelay = 0;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->frameFlags = SPRITE_PRIORITY(2);
  }

  return t;
}

/** Task_Item_Confusion, 0x0804BD3C: a frame of the confusion. It follows its player, on their layer, until it's over, and
 *  is drawn two frames in every four. */
void Task_Item_Confusion(void) {
  s8 playerId = ({
    struct ItemTask *it = TASK_DATA(gCurTask);
    it->playerId;
  });
  struct ItemTask *item = TASK_DATA(gCurTask);
  struct Sprite *s = &item->s;
  u32 odd;
  struct StageCamera *cam = &gStageCamera;

  TIME_WALK_FROM(at, 0x0804BD3C);
  TIME_WALK_TO(0x0804BD5C, confusionRuns, at, TIME_IF(CONFUSION_ALONE, gGameMode <= 1));
  if (gGameMode > 1) {
    struct MpPlayer *player = TASK_DATA(gMultiplayerPlayerTasks[playerId]);

    TIME_WALK(confusionRuns, at,
              TIME_IF(CONFUSION_CONFUSED, player->unk57 & (ITEM_CONFUSION | ITEM_SLOW_DOWN))
                  | TIME_IF(CONFUSION_INVERTED, GRAVITY_IS_INVERTED()));
    if (!(player->unk57 & (ITEM_CONFUSION | ITEM_SLOW_DOWN))) {
      TaskDestroy(gCurTask);
      TIME_WALK(confusionRuns, at, 0);
      return;
    }

    s->x = player->x - cam->x;
    s->y = player->y - cam->y;
    s->frameFlags &= ~SPRITE_FLAG_PRIORITY;
    s->frameFlags |= player->s.frameFlags & SPRITE_FLAG_PRIORITY;

    if (GRAVITY_IS_INVERTED()) {
      s->frameFlags |= SPRITE_FLAG_Y_FLIP;
    } else {
      s->frameFlags &= ~SPRITE_FLAG_Y_FLIP;
    }

    UpdateSpriteAnimation(s);
    TIME_WALK(confusionRuns, at, TIME_IF(CONFUSION_EVEN_TIME, gStageTime & 2) | TIME_IF(CONFUSION_ONE, playerId & 1));

    odd = playerId;
    {
#ifdef MATCHING
      register u32 one asm("r3") = 1;
#else
      u32 one = 1;
#endif
      odd &= one;
      if (((gStageTime & 2) && odd != one) || (!(gStageTime & 2) && odd != 0)) {
        DisplaySprite(s);
        TIME_WALK(confusionRuns, at, 0);
      }
    }
  } else {
    TaskDestroy(gCurTask);
    TIME_WALK(confusionRuns, at, 0);
    return;
  }
}
