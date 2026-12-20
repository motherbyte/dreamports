// The propeller: the long spinning blades of Egg Rocket and Cosmic Angel. It only spins where it stands.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/propeller.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "propeller.h"

// its sprite and the tiles it takes, 144 pixels by 24
#define ANIM_PROPELLER 515
#define TILES_PROPELLER 54
// where it comes among the sprites drawn
#define PROPELLER_OAM_ORDER 18
// its sprite's eighteenth flag, set for the propeller
#define PROPELLER_FLAG_18 0x40000
// a hitbox that isn't there
#define HITBOX_INACTIVE -1

/** The propeller's task: its entity and its sprite. */
struct Propeller {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
};

/** CreateEntity_Propeller, 0x08093420: the propeller's task for its entity and its sprite where it is in the
 *  stage. */
void CreateEntity_Propeller(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t =
      TaskCreate(CODE(Task_PropellerMain), sizeof(struct Propeller), 0x2000, 0, CODE(TaskDestructor_Propeller));
  struct Propeller *propeller = TASK_DATA(t);
  struct Sprite *s = &propeller->s;

  propeller->base.regionX = regionX;
  propeller->base.regionY = regionY;
  propeller->base.me = me;
  propeller->base.meX = me->x;
  propeller->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_PROPELLER);
  s->oamFlags = SPRITE_OAM_ORDER(PROPELLER_OAM_ORDER);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_PROPELLER;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = PROPELLER_FLAG_18;
  s->frameFlags |= SPRITE_PRIORITY(2);
}

/** Task_PropellerMain, 0x08093514: the propeller drawn where it is on the screen, a frame further through its spin,
 *  and gone once it's too far off the screen. */
void Task_PropellerMain(void) {
  struct Propeller *propeller = TASK_DATA(gCurTask);
  struct Sprite *s = &propeller->s;
  struct MapEntity *me = propeller->base.me;
  s16 x, y;

  x = TO_WORLD_POS(propeller->base.meX, propeller->base.regionX);
  y = TO_WORLD_POS(me->y, propeller->base.regionY);

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, propeller->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** TaskDestructor_Propeller, 0x0809359C: the propeller's tiles given back. */
void TaskDestructor_Propeller(struct Task *t) {
  struct Propeller *propeller = TASK_DATA(t);
  VramFree(propeller->s.graphics.dest);
}
