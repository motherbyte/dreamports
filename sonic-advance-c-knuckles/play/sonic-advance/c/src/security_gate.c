// Secret Base's security gate: a door open until the player stands in front of it, which then drops shut and stays a
// wall.
#include "core.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"

/** The gate's task: its entity, its sprite, how far down the door is, the frames it has left to fall, and how far
 *  before it the player sets it off. */
struct SecurityGate {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s8 dropped;
  /* 0x3D */ u8 dropFrames;
  /* 0x3E */ s16 triggerX;
};

void VramFree(void *addr);
u32 Coll_Player_Gate(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p, u32 hit);
void Task_SecurityGateMain(void);
void Task_SecurityGate1(void);
void Task_SecurityGate2(void);
void TaskDestructor_SecurityGateMain(struct Task *t);

/** CreateEntity_SecurityGate, 0x08088094: the gate's task for its entity on the map, set off from 10 pixels before
 *  its left side, or before its right when its first number is 0, and its sprite, open. */
void CreateEntity_SecurityGate(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_SecurityGateMain), sizeof(struct SecurityGate), 0x2000, 0,
                              CODE(TaskDestructor_SecurityGateMain));
  struct SecurityGate *gate = TASK_DATA(t);
  struct Sprite *s = &gate->s;

  gate->base.regionX = regionX;
  gate->base.regionY = regionY;
  gate->base.me = me;
  gate->base.meX = me->x;
  gate->base.id = id;

  gate->dropped = 0;
  gate->dropFrames = 0;

  if ((s8)me->d[0] == 0) {
    gate->triggerX = me->d[2] * 8 - 10;
  } else {
    gate->triggerX = -10;
  }

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(12);
  s->graphics.anim = 534;
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_SecurityGateMain, 0x08088170: the open gate where its entity is, which starts to drop once the player, alive,
 *  is in the stretch in front of it, as wide and as high as its entity's numbers say, and goes when it's far off. */
void Task_SecurityGateMain(void) {
  struct SecurityGate *gate = TASK_DATA(gCurTask);
  struct MapEntity *me = gate->base.me;
  struct Sprite *s = &gate->s;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(gate->base.meX, gate->base.regionX);
  worldY = TO_WORLD_POS(me->y, gate->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (!(gStagePlayer.moveState & 0x80) && (worldX - gate->triggerX) <= (gStagePlayer.x >> 8)
      && (worldX - gate->triggerX + me->d[2] * 8) >= (gStagePlayer.x >> 8) && worldY <= (gStagePlayer.y >> 8)
      && (worldY + me->d[3] * 8) >= (gStagePlayer.y >> 8)) {
    gate->dropped = 0;
    gate->dropFrames = 8;
    gCurTask->main = CODE(Task_SecurityGate1);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, gate->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else {
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** Task_SecurityGate1, 0x080882C4: the door dropping 6 pixels a frame for 8 frames, then down, at 48. */
void Task_SecurityGate1(void) {
  struct SecurityGate *gate = TASK_DATA(gCurTask);
  struct MapEntity *me = gate->base.me;
  struct Sprite *s = &gate->s;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(gate->base.meX, gate->base.regionX);
  worldY = TO_WORLD_POS(me->y, gate->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + gate->dropped;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, gate->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else {
    if (--gate->dropFrames == 0) {
      gate->dropped = 48;
      gCurTask->main = CODE(Task_SecurityGate2);
    } else {
      gate->dropped += 6;
    }

    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** Task_SecurityGate2, 0x080883CC: the door down, a wall each character alive meets. */
void Task_SecurityGate2(void) {
  struct SecurityGate *gate;
  struct Sprite *s;
  s16 worldX, worldY;
  struct MapEntity *me;
  s32 i;

  gate = TASK_DATA(gCurTask);
  me = gate->base.me;
  s = &gate->s;

  worldX = TO_WORLD_POS(gate->base.meX, gate->base.regionX);
  worldY = TO_WORLD_POS(me->y, gate->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + gate->dropped;

  i = 0;
  do {
    struct StagePlayer *p = PLAYER(i);

    if (!(p->moveState & 0x80)) {
      Coll_Player_Gate(s, worldX, worldY + gate->dropped, p, 0);
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, gate->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else {
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** TaskDestructor_SecurityGateMain, 0x08088518: the gate gone, its tiles given back. */
void TaskDestructor_SecurityGateMain(struct Task *t) {
  struct SecurityGate *gate = TASK_DATA(t);
  VramFree(gate->s.graphics.dest);
}
