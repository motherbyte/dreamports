// Angel Island's debris: a small piece, one of three kinds as its entity's first number says, that only moves through
// its own animation where it stands.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/updraft.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "debris.h"

// the three kinds, by the entity's first number: 0, 1 and any other, each with the tiles it takes
#define ANIM_DEBRIS_A 564
#define TILES_DEBRIS_A 1
#define ANIM_DEBRIS_C 566
#define TILES_DEBRIS_C 1
#define ANIM_DEBRIS_B 565
#define TILES_DEBRIS_B 2
#define KIND_A 0
#define KIND_C 1
// where it comes among the sprites drawn
#define DEBRIS_OAM_ORDER 18
// a hitbox that isn't there
#define HITBOX_INACTIVE -1

/** The debris' task: its entity and its sprite. */
struct Debris {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
};

/** CreateEntity_Interactable097, 0x0809215C: the debris' task for its entity and its sprite where it is in the
 *  stage, of the kind its entity's first number says. */
void CreateEntity_Interactable097(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Interactable097), sizeof(struct Debris), 0x2000, 0,
                              CODE(TaskDestructor_Interactable097));
  struct Debris *debris = TASK_DATA(t);
  struct Sprite *s = &debris->s;

  debris->base.regionX = regionX;
  debris->base.regionY = regionY;
  debris->base.me = me;
  debris->base.meX = me->x;
  debris->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  if ((s8)me->d[0] == KIND_A) {
    s->graphics.dest = VramMalloc(TILES_DEBRIS_A);
    s->graphics.anim = ANIM_DEBRIS_A;
    s->variant = 0;
  } else if ((s8)me->d[0] == KIND_C) {
    s->graphics.dest = VramMalloc(TILES_DEBRIS_C);
    s->graphics.anim = ANIM_DEBRIS_C;
    s->variant = 0;
#ifdef MATCHING
    asm("");
#endif
  } else {
    s->graphics.dest = VramMalloc(TILES_DEBRIS_B);
    s->graphics.anim = ANIM_DEBRIS_B;
    s->variant = 0;
  }

  s->oamFlags = SPRITE_OAM_ORDER(DEBRIS_OAM_ORDER);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_Interactable097, 0x0809226C: the debris drawn where it is on the screen, a frame further through its
 *  animation, and gone once it's too far off the screen. */
void Task_Interactable097(void) {
  struct Debris *debris = TASK_DATA(gCurTask);
  struct Sprite *s = &debris->s;
  struct MapEntity *me = debris->base.me;
  s16 x, y;

  x = TO_WORLD_POS(debris->base.meX, debris->base.regionX);
  y = TO_WORLD_POS(me->y, debris->base.regionY);

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, debris->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** TaskDestructor_Interactable097, 0x080922F4: the debris' tiles given back. */
void TaskDestructor_Interactable097(struct Task *t) {
  struct Debris *debris = TASK_DATA(t);
  VramFree(debris->s.graphics.dest);
}
