// The GamiGami: a crab that walks its stretch of ground from end to end, and at each end stops to throw a shot to
// either side before it turns back.
#include "core.h"
#include "stage_objects.h"
#include "task.h"

int Div(int num, int denom);
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));

// its sprite and its shot's, the tiles it takes, and where the shot's tiles always are
#define ANIM_GAMIGAMI 404
#define ANIM_GAMIGAMI_SHOT 410
#define TILES_GAMIGAMI 30
#define VRAM_GAMIGAMI_SHOT ((void *)0x06012620)
// how far it walks a frame, in 256ths of a pixel
#define GAMIGAMI_SPEED 160
// set while it walks right
#define GAMIGAMI_RIGHT 0x400
// the frame of its stop it throws on, and the last of them
#define GAMIGAMI_THROW 15
#define GAMIGAMI_STOP 18

/** The GamiGami's task: its entity and sprite, its speed and how far it has walked, in 256ths of a pixel, how far
 *  the ground has moved it up or down, the frames of its stop, which way it walks, and its ground's layer. */
struct GamiGami {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 speed;
  /* 0x40 */ s32 walked;
  /* 0x44 */ s16 groundY;
  /* 0x46 */ s16 frames;
  /* 0x48 */ s32 flags;
  /* 0x4C */ u8 layer;
};

/** A shot: its sprite, its place and speed across, in quarters of a pixel, and its speed down, in 256ths. */
struct GamiGamiShot {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 x;
  /* 0x34 */ s32 speedX;
  /* 0x38 */ s16 speedY;
};

void CreateEntity_GamiGami(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_GamiGami(void);
void Task_GamiGamiThrow(void);
void CreateGamiGamiShots(s16 worldX, s16 worldY);
void Task_GamiGamiShot(void);

/** CreateEntity_GamiGami, 0x0806BC80: the GamiGami's task for its entity and its sprite where it is in the stage,
 *  walking left, or right when the player is already past it. */
void CreateEntity_GamiGami(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_GamiGami), sizeof(struct GamiGami), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  struct GamiGami *gamigami = TASK_DATA(t);
  struct Sprite *s = &gamigami->s;

  gamigami->base.regionX = regionX;
  gamigami->base.regionY = regionY;
  gamigami->base.me = me;
  gamigami->base.meX = me->x;
  gamigami->base.id = id;

  gamigami->speed = -GAMIGAMI_SPEED;
  gamigami->walked = 0;
  gamigami->groundY = 0;
  gamigami->frames = 0;
  gamigami->flags = 0;
  gamigami->layer = me->d[3];

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);
  s->graphics.dest = VramMalloc(TILES_GAMIGAMI);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_GAMIGAMI;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);

  if ((gStagePlayer.x >> 8) >= TO_WORLD_POS(gamigami->base.meX, gamigami->base.regionX)) {
    gamigami->speed = GAMIGAMI_SPEED;
    gamigami->flags |= GAMIGAMI_RIGHT;
  }
}

/** Task_GamiGami, 0x0806BDC8: the GamiGami walking, kept on the ground under it, and stopping to throw at either end
 *  of its stretch. Off the screen it goes, and so it does when the player beats it. */
void Task_GamiGami(void) {
  struct GamiGami *gamigami = TASK_DATA(gCurTask);
  struct Sprite *s = &gamigami->s;
  struct MapEntity *me = gamigami->base.me;
  u8 rotation;
  s32 fromX, fromY, worldX, worldY;

  worldX = TO_WORLD_POS(gamigami->base.meX, gamigami->base.regionX);
  worldY = TO_WORLD_POS(me->y, gamigami->base.regionY);

  fromX = worldX;
  fromY = worldY;
  gamigami->walked += gamigami->speed;
  worldX += Div(gamigami->walked, 0x100);

  worldY -= 6;
  worldY += gamigami->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, gamigami->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (gamigami->layer != 0) {
    gamigami->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));
  } else {
    gamigami->groundY += EntitySensorCast(worldY, worldX, 0, 8, &rotation, CODE(GetTileHeightAndRotation));
  }

  if (Div(gamigami->walked, 0x100) <= (s8)me->d[0] * 8) {
    if (~gamigami->flags & GAMIGAMI_RIGHT) {
      gamigami->speed = GAMIGAMI_SPEED;
      gamigami->frames = 0;
      gamigami->flags |= GAMIGAMI_RIGHT;
      s->variant = 1;
      gCurTask->main = CODE(Task_GamiGamiThrow);
    }
  } else if (Div(gamigami->walked, 0x100) >= ((s8)me->d[0] + me->d[2]) * 8) {
    if (gamigami->flags & GAMIGAMI_RIGHT) {
      gamigami->speed = -GAMIGAMI_SPEED;
      gamigami->frames = 0;
      gamigami->flags &= ~GAMIGAMI_RIGHT;
      s->variant = 1;
      gCurTask->main = CODE(Task_GamiGamiThrow);
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_GamiGamiThrow, 0x0806BFAC: the GamiGami stopped at an end of its stretch, throwing its two shots on the
 *  fifteenth frame and walking back after the eighteenth. */
void Task_GamiGamiThrow(void) {
  struct GamiGami *gamigami = TASK_DATA(gCurTask);
  struct Sprite *s = &gamigami->s;
  struct MapEntity *me = gamigami->base.me;
  u8 rotation;
  s32 fromX, fromY, worldX, worldY;

  worldX = TO_WORLD_POS(gamigami->base.meX, gamigami->base.regionX);
  worldY = TO_WORLD_POS(me->y, gamigami->base.regionY);

  fromX = worldX;
  fromY = worldY;
  worldX += Div(gamigami->walked, 0x100);

  worldY -= 6;
  worldY += gamigami->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (++gamigami->frames == GAMIGAMI_THROW) {
    CreateGamiGamiShots(worldX, worldY - 20);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, gamigami->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (gamigami->layer != 0) {
    gamigami->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));
  } else {
    gamigami->groundY += EntitySensorCast(worldY, worldX, 0, 8, &rotation, CODE(GetTileHeightAndRotation));
  }

  if (gamigami->frames > GAMIGAMI_STOP) {
    s->variant = 0;
    gCurTask->main = CODE(Task_GamiGami);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** CreateGamiGamiShots, 0x0806C144: the two shots, one to each side of where they're thrown from, each a task of its
 *  own going up at first. */
void CreateGamiGamiShots(s16 worldX, s16 worldY) {
  s32 i;

  for (i = 0; i < 2; i++) {
    struct Task *t = TaskCreate(CODE(Task_GamiGamiShot), sizeof(struct GamiGamiShot), 0x3000, 0, NULL);
    struct GamiGamiShot *shot = TASK_DATA(t);
    struct Sprite *s = &shot->s;
#ifdef MATCHING
    // the right shot's place, worked out before either as the console's compiler has it
    s32 rightX = worldX + 8;
#endif
    s32 right = 6;
    s32 left = -6;

    shot->x = worldX * 4;
    shot->speedY = -0x200;
    shot->speedX = right;

    if (i != 0) {
      shot->speedX = left;
      shot->x = (worldX - 14) * 4;
      s->x = worldX - 8;
    } else {
      shot->x = (worldX + 14) * 4;
      s->x = worldX + 8;
    }

    s->y = worldY;

    s->graphics.dest = VRAM_GAMIGAMI_SHOT;
    s->oamFlags = SPRITE_OAM_ORDER(9);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_GAMIGAMI_SHOT;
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
}

/** Task_GamiGamiShot, 0x0806C218: a shot flying to its side and falling faster each frame, hurting a player it
 *  touches, and gone once it's off the screen. Its sprite keeps its place in the stage between frames. */
void Task_GamiGamiShot(void) {
  struct GamiGamiShot *shot = TASK_DATA(gCurTask);
  struct Sprite *s = &shot->s;
  s32 worldX, worldY;

  shot->x += shot->speedX;
  s->x = shot->x >> 2;

  shot->speedY += 40;
  s->y += shot->speedY >> 8;
  worldX = shot->s.x;
  worldY = shot->s.y;

  Coll_Player_Projectile(s, worldX, worldY);

  shot->s.x -= gStageCamera.x;
  shot->s.y -= gStageCamera.y;

  if ((u16)(s->x + 20) > 240 + 36 || s->y + 20 < 0 || s->y > 160 + 80) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s->x = worldX;
  s->y = worldY;
}
