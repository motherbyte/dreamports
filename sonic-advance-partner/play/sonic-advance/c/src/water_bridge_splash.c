// The splash at the foot of a water bridge: water thrown up where the arc meets the stage, drawn where its entity is
// until it's off the screen.
#include "core.h"
#include "malloc.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"

// the splash's sprite, and the tiles it takes
#define ANIM_WATER_BRIDGE_SPLASH 473
#define TILES_WATER_BRIDGE_SPLASH 49

/** The splash's task: its entity, where it is in the stage and its sprite. */
struct WaterBridgeSplash {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ s32 worldX;
  /* 0x08 */ s32 worldY;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 unused;
  /* 0x3D */ u8 meX;
};

void Task_WaterBridgeSplash(void);
void TaskDestructor_WaterBridgeSplash(struct Task *t);

/** CreateEntity_WaterBridgeSplash, 0x0804DDA8: the splash's task for its entity, and its sprite. */
void CreateEntity_WaterBridgeSplash(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_WaterBridgeSplash), sizeof(struct WaterBridgeSplash), 0x2000, 0,
                              CODE(TaskDestructor_WaterBridgeSplash));
  struct WaterBridgeSplash *splash = TASK_DATA(t);
  struct Sprite *s;
  s32 worldX, worldY;

  splash->me = me;
  splash->meX = me->x;
  splash->unused = 0;

  // the region's place first, then the entity's in it, as the original adds them
  worldX = (regionX << 8) + me->x * 8;
  worldY = (regionY << 8) + me->y * 8;

  splash->worldX = worldX;
  splash->worldY = worldY;

  s = &splash->s;
  s->graphics.dest = VramMalloc(TILES_WATER_BRIDGE_SPLASH);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_WATER_BRIDGE_SPLASH;
  s->variant = 0;
  s->prevVariant = 0xFF;
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(1);

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);
}

/** Task_WaterBridgeSplash, 0x0804DE84: a frame of the splash, drawn where it is on the screen, until it's off the
 *  screen, when it goes and its entity can make it again. */
void Task_WaterBridgeSplash(void) {
  struct WaterBridgeSplash *splash = TASK_DATA(gCurTask);
  struct Sprite *s = &splash->s;

  if (IS_OUT_OF_DISPLAY_RANGE(splash->worldX, splash->worldY)) {
    splash->me->x = splash->meX;
    TaskDestroy(gCurTask);
    return;
  }

  s->x = splash->worldX - gStageCamera.x;
  s->y = splash->worldY - gStageCamera.y;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** TaskDestructor_WaterBridgeSplash, 0x0804DF04: the splash's tiles given back. */
void TaskDestructor_WaterBridgeSplash(struct Task *t) {
  struct WaterBridgeSplash *splash = TASK_DATA(t);
  struct Sprite *s = &splash->s;
  TIME(0x0804DF04, 0x0804DF10, 0x08006C35, IW, IW);
  VramFree(s->graphics.dest);
  TIME(0x0804DF12, 0x0804DF14, BACK);
}
