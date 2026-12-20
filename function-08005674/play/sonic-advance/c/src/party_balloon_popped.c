// The party balloon popping, after a character has touched it (party_balloon.c), and its tiles given back when its
// task ends.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "party_balloon_popped.h"

/** The balloon's task, as party_balloon.c has it: its entity, its sprite, a word it clears, and how many frames are
 *  left of its popping. */
struct PartyBalloon {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 unk3C;
  /* 0x40 */ u8 popFrames;
};

/** Task_PartyBalloonPopped, 0x0807EF2C: a frame of the balloon popping. When its frames of popping are over, or it's
 *  off the screen, it goes, and its entity is given back to the map. */
void Task_PartyBalloonPopped(void) {
  struct PartyBalloon *balloon = TASK_DATA(gCurTask);
  struct Sprite *s = &balloon->s;
  struct MapEntity *me = balloon->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(balloon->base.meX, balloon->base.regionX);
  worldY = TO_WORLD_POS(me->y, balloon->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, balloon->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (--balloon->popFrames == 0) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, balloon->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** TaskDestructor_PartyBalloon, 0x0807EFE0: the balloon gone, its sprite's tiles given back. */
void TaskDestructor_PartyBalloon(struct Task *t) {
  struct PartyBalloon *balloon = TASK_DATA(t);
  VramFree(balloon->s.graphics.dest);
}
