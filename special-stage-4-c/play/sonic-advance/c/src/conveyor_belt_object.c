// The conveyor belt you see: a solid belt, wide or slim and in one of two variants, as its entity says. It only
// stands and plays its animation; what carries a character along a belt is conveyor_belt.c.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/conveyor_belt_object.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "conveyor_belt_object.h"

u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);

// how many characters play, one or two
#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)

// the belts' sprites, a wide and a slim one for a first act and for a second, and the tiles a wide and a slim one take
#define ANIM_CONVEYOR_BELT_WIDE 508
#define ANIM_CONVEYOR_BELT_SLIM 509
#define ANIM_CONVEYOR_BELT_WIDE_ACT_2 604
#define ANIM_CONVEYOR_BELT_SLIM_ACT_2 603
#define TILES_CONVEYOR_BELT_WIDE 36
#define TILES_CONVEYOR_BELT_SLIM 27
// which act a level is: its number's lowest bit, 0 for a first act
#define LEVEL_TO_ACT(level) ((level) & 1)
#define ACT_1 0
// the four belts an entity's first number picks: wide or slim, each in its first or its second variant
#define BELT_WIDE 0
#define BELT_WIDE_VARIANT_1 1
#define BELT_SLIM 2
#define BELT_SLIM_VARIANT_1 3
// a hitbox that isn't there
#define HITBOX_INACTIVE -1

/** The belt's task: its entity and its sprite, and two numbers nothing reads. */
struct ConveyorBeltObject {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 unk3C;
  /* 0x40 */ u8 unk40;
};

/** CreateEntity_ConveyorBeltObject, 0x08092C38: the belt's task for its entity and its sprite where it is in the
 *  stage: wide or slim and in its first or second variant by its entity's first number, in the look of a first act or
 *  of a second. Any other number leaves it with no sprite. */
void CreateEntity_ConveyorBeltObject(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_ConveyorBeltObject), sizeof(struct ConveyorBeltObject), 0x2000, 0,
                              CODE(TaskDestructor_ConveyorBeltObject));
  struct ConveyorBeltObject *belt = TASK_DATA(t);
  struct Sprite *s = &belt->s;

  belt->base.regionX = regionX;
  belt->base.regionY = regionY;
  belt->base.me = me;
  belt->base.meX = me->x;
  belt->base.id = id;
  belt->unk3C = 0;
  belt->unk40 = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  if (LEVEL_TO_ACT(gCurrentLevel) != ACT_1) {
    if ((s8)me->d[0] == BELT_WIDE) {
      s->graphics.dest = VramMalloc(TILES_CONVEYOR_BELT_WIDE);
      s->graphics.anim = ANIM_CONVEYOR_BELT_WIDE_ACT_2;
      s->variant = 0;
    } else if ((s8)me->d[0] == BELT_WIDE_VARIANT_1) {
      s->graphics.dest = VramMalloc(TILES_CONVEYOR_BELT_WIDE);
      s->graphics.anim = ANIM_CONVEYOR_BELT_WIDE_ACT_2;
      s->variant = 1;
    } else if ((s8)me->d[0] == BELT_SLIM) {
      s->graphics.dest = VramMalloc(TILES_CONVEYOR_BELT_SLIM);
      s->graphics.anim = ANIM_CONVEYOR_BELT_SLIM_ACT_2;
      s->variant = 0;
    } else if ((s8)me->d[0] == BELT_SLIM_VARIANT_1) {
      s->graphics.dest = VramMalloc(TILES_CONVEYOR_BELT_SLIM);
      s->graphics.anim = ANIM_CONVEYOR_BELT_SLIM_ACT_2;
      s->variant = 1;
    }
  } else {
    if ((s8)me->d[0] == BELT_WIDE) {
      s->graphics.dest = VramMalloc(TILES_CONVEYOR_BELT_WIDE);
      s->graphics.anim = ANIM_CONVEYOR_BELT_WIDE;
      s->variant = 0;
    } else if ((s8)me->d[0] == BELT_WIDE_VARIANT_1) {
      s->graphics.dest = VramMalloc(TILES_CONVEYOR_BELT_WIDE);
      s->graphics.anim = ANIM_CONVEYOR_BELT_WIDE;
      s->variant = 1;
    } else if ((s8)me->d[0] == BELT_SLIM) {
      s->graphics.dest = VramMalloc(TILES_CONVEYOR_BELT_SLIM);
      s->graphics.anim = ANIM_CONVEYOR_BELT_SLIM;
      s->variant = 0;
    } else if ((s8)me->d[0] == BELT_SLIM_VARIANT_1) {
      s->graphics.dest = VramMalloc(TILES_CONVEYOR_BELT_SLIM);
      s->graphics.anim = ANIM_CONVEYOR_BELT_SLIM;
      s->variant = 1;
    }
  }

  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_ConveyorBeltObject, 0x08092DE8: the belt where it is on the screen, solid to the player and to the partner
 *  when there is one, gone once it's too far off the screen, and otherwise a frame further through its animation
 *  and drawn. */
void Task_ConveyorBeltObject(void) {
  struct ConveyorBeltObject *belt = TASK_DATA(gCurTask);
  struct Sprite *s = &belt->s;
  struct MapEntity *me = belt->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(belt->base.meX, belt->base.regionX);
  worldY = TO_WORLD_POS(me->y, belt->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  sub_80096B0(s, worldX, worldY, &gStagePlayer);

  if (gNumSingleplayerCharacters == 2) {
    sub_80096B0(s, worldX, worldY, &gStagePartner);
  }

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, belt->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else {
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** TaskDestructor_ConveyorBeltObject, 0x08092EB4: the belt's tiles given back. */
void TaskDestructor_ConveyorBeltObject(struct Task *t) {
  struct ConveyorBeltObject *belt = TASK_DATA(t);
  VramFree(belt->s.graphics.dest);
}
