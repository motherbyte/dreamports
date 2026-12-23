// The Mole: an enemy in the ground that comes up for a second at a time, facing the player, and stays down for good
// once it's beaten.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"

u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);

// its sprite and the tiles it takes
#define ANIM_MOLE 434
#define TILES_MOLE 16
// the sprite drawn mirrored
#define MOLE_X_FLIP 0x400
// how long it stays down, and up, in frames
#define MOLE_WAIT 60

/** The Mole's task: its entity and sprite, and the frames it has waited. */
struct Mole {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s16 frames;
  /* 0x3E */ u8 unk3E;
};

void Task_Mole(void);
void Task_Mole_8071640(void);
void Task_Mole2(void);

/** CreateEntity_Mole, 0x08071148: the Mole's task for its entity, one that comes up while its entity's second number
 *  isn't 0 and one that stays down when it is, and its sprite where it is in the stage. */
void CreateEntity_Mole(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct Mole *mole;
  struct Sprite *s;

  if ((s8)me->d[1] != 0) {
    t = TaskCreate(CODE(Task_Mole), sizeof(struct Mole), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  } else {
    t = TaskCreate(CODE(Task_Mole2), sizeof(struct Mole), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  }

  mole = TASK_DATA(t);
  s = &mole->s;

  mole->base.regionX = regionX;
  mole->base.regionY = regionY;
  mole->base.me = me;
  mole->base.meX = me->x;
  mole->base.id = id;
  mole->frames = 0;
  mole->unk3E = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);
  s->graphics.dest = VramMalloc(TILES_MOLE);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_MOLE;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
}

/** Task_Mole, 0x08071260: the Mole down for a second, then coming up facing the player. Off the screen it goes. */
void Task_Mole(void) {
  struct Mole *mole = TASK_DATA(gCurTask);
  struct Sprite *s = &mole->s;
  struct MapEntity *me = mole->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(mole->base.meX, mole->base.regionX);
  worldY = TO_WORLD_POS(me->y, mole->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, mole->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (++mole->frames >= MOLE_WAIT) {
    mole->frames = 0;
    s->variant = 1;
#ifndef MATCHING
    // Bug fixes: coming up it drops the box it kept from when it was last up, which the cartridge hits it by for
    // its first frames (mole.js)
    if (sa_fixes_on()) s->hitboxes[0].index = -1;
#endif

    if (worldX > (gStagePlayer.x >> 8)) {
      s->frameFlags &= ~MOLE_X_FLIP;
    } else {
      s->frameFlags |= MOLE_X_FLIP;
    }

    gCurTask->main = CODE(Task_Mole_8071640);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_Mole_8071640, 0x08071348: the Mole up for a second, then going down again. Beaten, it goes down and its
 *  entity is told to keep it there. */
void Task_Mole_8071640(void) {
  struct Mole *mole = TASK_DATA(gCurTask);
  struct Sprite *s = &mole->s;
  struct MapEntity *me = mole->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(mole->base.meX, mole->base.regionX);
  worldY = TO_WORLD_POS(me->y, mole->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, mole->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (++mole->frames >= MOLE_WAIT) {
    mole->frames = 0;
    s->variant = 0;
    gCurTask->main = CODE(Task_Mole);
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY) != 0) {
    s->variant = 0;
    me->d[1] = 0;
    gCurTask->main = CODE(Task_Mole2);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_Mole2, 0x0807143C: a beaten Mole, down for good, until it's off the screen. */
void Task_Mole2(void) {
  struct Mole *mole = TASK_DATA(gCurTask);
  struct Sprite *s = &mole->s;
  struct MapEntity *me = mole->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(mole->base.meX, mole->base.regionX);
  worldY = TO_WORLD_POS(me->y, mole->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, mole->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}
