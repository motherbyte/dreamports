// The Oct: an octopus that hangs in the air until the player comes near, then floats to and fro along its stretch,
// slowing to a stop and back at each end, and now and then drops a shot straight down. Its sprite is its left half,
// drawn a second time mirrored for its right.
// Sources: SAT-R/sa1 at fdd8956, src/game/enemies/oct.c.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "oct.h"

int Div(int num, int denom);
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);
extern const s16 gSineTable[];

// its sprite and the tiles it takes, and its sprite's poses: floating, and dropping a shot
#define ANIM_OCT 433
#define TILES_OCT 8
#define POSE_FLOAT 0
#define POSE_SHOOT 1
// its shot's sprite, and where its tiles are kept
#define ANIM_OCT_SHOT 436
#define OCT_SHOT_DEST ((void *)0x06012600)
// the sprite drawn the other way round, for its right half
#define SPRITE_FLIP_X 0x400
// a hitbox that isn't there
#define HITBOX_INACTIVE -1
// its speed floating, in 256ths of a pixel a frame
#define OCT_SPEED 0xC0
// how near across the player has to be for it to start floating, in pixels
#define OCT_SEES 120
// a tile's width in pixels
#define TILE_WIDTH 8
// the frames of a turn at an end of its stretch, the half turn of the sine table they go through, and the share of
// the table's height it moves by each frame
#define TURN_FRAMES 30
#define SIN_HALF_TURN 0x400
#define TURN_SHARE 55
// the frames it waits after a shot before the next
#define OCT_REST_FRAMES 60
// the frame of its shooting pose the shot comes out at, how far above its place, and the frames of the pose
#define SHOT_FRAME 20
#define SHOT_ABOVE 2
#define SHOOT_FRAMES 26
// the shot's speed down, in 256ths of a pixel a frame
#define SHOT_SPEED 0x200

/** The Oct's task: its entity and sprite, how far it has floated, in 256ths of a pixel, its speed, the frames of its
 *  turn or shot, the frames left of its rest, and whether it has already turned at the end it is at. */
struct Oct {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 floated;
  /* 0x40 */ s16 speed;
  /* 0x42 */ s16 frames;
  /* 0x44 */ s16 rest;
  /* 0x46 */ u8 turned;
};

/** The shot's task: its sprite, where it is in the stage, in 256ths of a pixel, and its speed down. */
struct OctProjectile {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 x;
  /* 0x34 */ s32 y;
  /* 0x38 */ u8 filler38[2];
  /* 0x3A */ s16 speedY;
};

/** CreateEntity_Oct, 0x0806FDDC: the Oct's task for its entity and its sprite where it is in the stage, set to float
 *  left. */
void CreateEntity_Oct(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_OctInit), sizeof(struct Oct), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  struct Oct *oct = TASK_DATA(t);
  struct Sprite *s = &oct->s;

  oct->base.regionX = regionX;
  oct->base.regionY = regionY;
  oct->base.me = me;
  oct->base.meX = me->x;
  oct->base.id = id;

  oct->speed = -OCT_SPEED;
  oct->floated = 0;
  oct->frames = 0;
  oct->rest = 0;
  oct->turned = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_OCT);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->prevVariant = 0xFF;
  s->graphics.anim = ANIM_OCT;
  s->variant = POSE_FLOAT;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
}

/** Task_OctInit, 0x0806FEFC: the Oct hanging where it is until the player is near across, then floating. Off the
 *  screen it goes, and so it does when the player beats it. */
void Task_OctInit(void) {
  struct Oct *oct = TASK_DATA(gCurTask);
  struct Sprite *s = &oct->s;
  struct MapEntity *me = oct->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;

  worldX = TO_WORLD_POS(oct->base.meX, oct->base.regionX);
  worldY = TO_WORLD_POS(me->y, oct->base.regionY);

  fromX = worldX;
  fromY = worldY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, oct->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if ((worldX - OCT_SEES < (gStagePlayer.x >> 8)) && (worldX + OCT_SEES > (gStagePlayer.x >> 8))) {
    s->variant = POSE_FLOAT;
    gCurTask->main = CODE(Task_OctFloat);
  }

  UpdateSpriteAnimation(s);

  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLIP_X;
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLIP_X;
}

/** Task_OctFloat, 0x08070044: the Oct floating along its stretch, turning once at each end, and stopping to drop a
 *  shot between them whenever it has rested. Off the screen it goes, and so it does when the player beats it. */
void Task_OctFloat(void) {
  struct Oct *oct = TASK_DATA(gCurTask);
  struct Sprite *s = &oct->s;
  struct MapEntity *me = oct->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;

  worldX = TO_WORLD_POS(oct->base.meX, oct->base.regionX);
  worldY = TO_WORLD_POS(me->y, oct->base.regionY);

  fromX = worldX;
  fromY = worldY;

  oct->floated += oct->speed;

  worldX += oct->floated >> 8;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, oct->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if ((oct->floated >> 8) <= (s8)me->d[0] * TILE_WIDTH) {
    if (!oct->turned) {
      oct->turned = 1;
      oct->speed = +OCT_SPEED;
      oct->frames = 0;
      gCurTask->main = CODE(Task_OctTurn);
    }
  } else if ((oct->floated >> 8) >= ((s8)me->d[0] + me->d[2]) * TILE_WIDTH) {
    if (!oct->turned) {
      oct->turned = 1;
      oct->speed = -OCT_SPEED;
      oct->frames = 0;
      gCurTask->main = CODE(Task_OctTurn);
    }
  } else {
    oct->turned = 0;

    if (oct->rest != 0) {
      oct->rest--;
    } else {
      oct->rest = OCT_REST_FRAMES;
      oct->frames = 0;
      s->variant = POSE_SHOOT;
      gCurTask->main = CODE(Task_OctShoot);
    }
  }

  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLIP_X;
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLIP_X;
}

/** Task_OctTurn, 0x08070224: the Oct at an end of its stretch, carried on past it and back along half a turn of the
 *  sine table, then floating the other way. Off the screen it goes, and so it does when the player beats it. */
void Task_OctTurn(void) {
  struct Oct *oct = TASK_DATA(gCurTask);
  struct Sprite *s = &oct->s;
  struct MapEntity *me = oct->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;

  worldX = TO_WORLD_POS(oct->base.meX, oct->base.regionX);
  worldY = TO_WORLD_POS(me->y, oct->base.regionY);

  fromX = worldX;
  fromY = worldY;

  if (oct->speed < 0) {
    oct->floated += Div(gSineTable[Div(SIN_HALF_TURN, TURN_FRAMES) * oct->frames], TURN_SHARE);
  } else {
    oct->floated -= Div(gSineTable[Div(SIN_HALF_TURN, TURN_FRAMES) * oct->frames], TURN_SHARE);
  }

  worldX += oct->floated >> 8;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, oct->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (++oct->frames >= TURN_FRAMES) {
    s->prevVariant = 0xFF;
    s->graphics.anim = ANIM_OCT;
    s->variant = POSE_FLOAT;
    gCurTask->main = CODE(Task_OctFloat);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLIP_X;
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLIP_X;
}

/** Task_OctShoot, 0x080703F8 to 0x08070400: the Oct stopped in its shooting pose, dropping its shot part of the way
 *  through, then floating again. Off the screen it goes, and so it does when the player beats it. */
void Task_OctShoot(void) {
  struct Oct *oct = TASK_DATA(gCurTask);
  struct Sprite *s = &oct->s;
  struct MapEntity *me = oct->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;

  worldX = TO_WORLD_POS(oct->base.meX, oct->base.regionX);
  worldY = TO_WORLD_POS(me->y, oct->base.regionY);

  fromX = worldX;
  fromY = worldY;

  worldX += oct->floated >> 8;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, oct->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (++oct->frames == SHOT_FRAME) {
    CreateOctProjectile(worldX, worldY - SHOT_ABOVE);
  }
  if (oct->frames == SHOOT_FRAMES) {
    s->prevVariant = 0xFF;
    s->graphics.anim = ANIM_OCT;
    s->variant = POSE_FLOAT;
    gCurTask->main = CODE(Task_OctFloat);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLIP_X;
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLIP_X;
}

/** CreateOctProjectile, 0x08070564: the task of an Oct's shot and its sprite at a place in the stage, falling. */
void CreateOctProjectile(s16 worldX, s16 worldY) {
  struct Task *t = TaskCreate(CODE(Task_OctProjectile), sizeof(struct OctProjectile), 0x3000, 0, NULL);
  struct OctProjectile *proj = TASK_DATA(t);
  struct Sprite *s = &proj->s;

  proj->x = worldX << 8;
  proj->y = worldY << 8;
  proj->speedY = SHOT_SPEED;

  s->x = worldX;
  s->y = worldY;

  s->graphics.dest = OCT_SHOT_DEST;
  s->oamFlags = SPRITE_OAM_ORDER(9);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_OCT_SHOT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
}

/** Task_OctProjectile, 0x08070614: an Oct's shot falling, hurting a player it touches, until it's off the screen. Its
 *  sprite keeps its place in the stage between frames, and its place on the screen only while it's drawn. */
void Task_OctProjectile(void) {
  struct OctProjectile *proj = TASK_DATA(gCurTask);
  struct Sprite *s = &proj->s;
  s16 worldX, worldY;

  s->x = proj->x >> 8;
  proj->y += proj->speedY;

  s->y = proj->y >> 8;
  worldX = proj->s.x;
  worldY = proj->s.y;

  Coll_Player_Projectile(s, worldX, worldY);

  s->x -= gStageCamera.x;
  s->y -= gStageCamera.y;

  if (((u16)(s->x + 20) > 240 + 36) || (s->y + 20 < 0) || (s->y > 160 + 80)) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s->x = worldX;
  s->y = worldY;
}
