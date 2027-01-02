// Yukimaru on a wall: a snowman climbing a wall on Ice Mountain, throwing snowballs across at the player.
// Sources: SAT-R/sa1 at fdd8956, src/game/enemies/yukimaru.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "yukimaru.h"
#include "yukimaru_wall.h"

u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));

// its sprites' tiles, each half of it, and the animations: throwing, and walking
#define TILES_YUKIMARU 8
#define ANIM_YUKIMARU_WALL 423
#define YUKIMARU_THROWING 0
#define YUKIMARU_WALKING 1
// how far it climbs a frame, in 256ths of a pixel, and the frames before it can throw again
#define YUKIMARU_SPEED 0xA0
// its sprite drawn the other way round, as it climbs one way rather than the other
#define SPRITE_FLIP_X 0x400

s32 GetTileWidthAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);
void Task_YukimaruWallThrow(void);
void Task_YukimaruWallLeft(void);
void Task_YukimaruWallLeftThrow(void);

// its sprite drawn turned upside down, over the plain one
#define SPRITE_FLIP_Y 0x800
#define ANIM_YUKIMARU_WALL 423
// where its snowball leaves from, in pixels from it, and the frames before it can throw again
#define SNOWBALL_RIGHT 10
#define YUKIMARU_WALL_RELOAD 60

/** Yukimaru on a wall: its entity twice over, for its sprite and the copy it is drawn with turned upside
 *  down, how fast it climbs, where the wall has moved it across, how far it has climbed, the frames of its
 *  throw, and the frames before it can throw again. */
struct YukimaruWall {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct SpriteBase base2;
  /* 0x48 */ struct Sprite s2;
  /* 0x78 */ s16 speed;
  /* 0x7A */ s16 wallX;
  /* 0x7C */ s16 walked;
  /* 0x7E */ s16 throwTimer;
  /* 0x80 */ s16 reload;
  /* 0x82 */ u8 side;
};

/** CreateEntity_YukimaruWall, 0x08071C4C: Yukimaru on a wall's task for its entity, climbing left, and its
 *  two sprites where it is in the stage, each with its own tiles: the plain one, and the copy drawn over it
 *  turned upside down. Its first number turned by its side's way decides which way it climbs and throws. */
void CreateEntity_YukimaruWall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;

  if ((s8)me->d[0] != 0) {
    t = TaskCreate(CODE(Task_YukimaruWallLeft), sizeof(struct YukimaruWall), 0x2000, 0, CODE(TaskDestructor_YukimaruWall));
  } else {
    t = TaskCreate(CODE(Task_YukimaruWall), sizeof(struct YukimaruWall), 0x2000, 0, CODE(TaskDestructor_YukimaruWall));
  }
  {
    struct YukimaruWall *yukimaru = TASK_DATA(t);
    struct Sprite *s = &yukimaru->s;

    s->graphics.dest = VramMalloc(TILES_YUKIMARU);
    yukimaru->base.regionX = regionX;
    yukimaru->base.regionY = regionY;
    yukimaru->base.me = me;
    yukimaru->base.meX = me->x;
    yukimaru->base.id = id;

    yukimaru->speed = -YUKIMARU_SPEED;
    yukimaru->wallX = 0;
    yukimaru->walked = 0;
    yukimaru->throwTimer = 0;
    yukimaru->reload = 0;
    yukimaru->side = (s8)me->d[0];

    s->x = TO_WORLD_POS(me->x, regionX);
    s->y = TO_WORLD_POS(me->y, regionY);

    SET_MAP_ENTITY_INITIALIZED(me);

    s->oamFlags = 0;
    s->graphics.size = 0;
    s->graphics.anim = ANIM_YUKIMARU_WALL;
    s->variant = YUKIMARU_WALKING;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = SPRITE_PRIORITY(2);

    UpdateSpriteAnimation(s);

    if ((s8)me->d[0] != 1) {
      s->frameFlags |= SPRITE_FLIP_X;
    }

    s = &yukimaru->s2;
    s->graphics.dest = VramMalloc(TILES_YUKIMARU);
    yukimaru->base2.regionX = regionX;
    yukimaru->base2.regionY = regionY;
    yukimaru->base2.me = me;
    yukimaru->base2.meX = me->x;
    yukimaru->base2.id = id;

    yukimaru->speed = -YUKIMARU_SPEED;
    yukimaru->wallX = 0;
    yukimaru->walked = 0;
    yukimaru->throwTimer = 0;

    s->x = TO_WORLD_POS(me->x, regionX);
    s->y = TO_WORLD_POS(me->y, regionY);

    SET_MAP_ENTITY_INITIALIZED(me);

    s->oamFlags = 0;
    s->graphics.size = 0;
    s->graphics.anim = ANIM_YUKIMARU_WALL;
    s->variant = YUKIMARU_WALKING;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = SPRITE_PRIORITY(2);

    if ((s8)me->d[0] != 1) {
      s->frameFlags |= SPRITE_FLIP_X;
    }

    UpdateSpriteAnimation(s);
  }
}

/** Task_YukimaruWall, 0x08072280: Yukimaru climbing a wall on its right side, kept against the wall. At
 *  either end it turns, and in between, once it can throw again, the player over it within 8 pixels across
 *  makes it stop to throw a snowball across. It goes once its place and its sprite are both off the screen,
 *  and when the player beats it. */
void Task_YukimaruWall(void) {
  struct YukimaruWall *yukimaru = TASK_DATA(gCurTask);
  struct Sprite *s = &yukimaru->s;
  struct Sprite *s2 = &yukimaru->s2;
  struct MapEntity *me = yukimaru->base.me;
  s16 worldX, worldY;
  s32 worldX2, worldY2;
  s16 deltaX, deltaY;

  worldX = TO_WORLD_POS(yukimaru->base.meX, yukimaru->base.regionX);
  worldY = TO_WORLD_POS(me->y, yukimaru->base.regionY);

  worldX2 = worldX;
  worldY2 = worldY;

  yukimaru->walked += yukimaru->speed;

  deltaY = worldY + (yukimaru->walked >> 8);
  deltaX = worldX + yukimaru->wallX;

  s->x = deltaX - gStageCamera.x;
  s->y = deltaY - gStageCamera.y;

  s2->x = deltaX - gStageCamera.x;
  s2->y = deltaY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX2, worldY2) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, yukimaru->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, deltaX, deltaY)) {
    TaskDestroy(gCurTask);
    return;
  }

  yukimaru->wallX -= EntitySensorCast(deltaX, deltaY, 1, -8, NULL, CODE(GetTileWidthAndRotation));

  if ((yukimaru->walked >> 8) <= ((s8)me->d[1]) * 8) {
    yukimaru->speed = YUKIMARU_SPEED;
  } else if ((yukimaru->walked >> 8) >= ((s8)me->d[1] + me->d[3]) * 8) {
    yukimaru->speed = -YUKIMARU_SPEED;
  } else if (yukimaru->reload != 0) {
    yukimaru->reload--;
  } else {
    if (((gStagePlayer.x >> 8) >= deltaX) && ((gStagePlayer.y >> 8) <= deltaY + 8) && (deltaY - 8 <= (gStagePlayer.y >> 8))) {
      yukimaru->reload = YUKIMARU_WALL_RELOAD;
      yukimaru->throwTimer = 0;
      s->variant = YUKIMARU_THROWING;
      s2->variant = YUKIMARU_THROWING;
      gCurTask->main = CODE(Task_YukimaruWallThrow);
    }
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  s2->frameFlags |= SPRITE_FLIP_Y;
  DisplaySprite(s2);
  s2->frameFlags &= ~SPRITE_FLIP_Y;
}

u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);

// the frame of its throw the snowball leaves its hand, and the frame the throw ends and it climbs again
#define YUKIMARU_WALL_LET_GO 4
#define YUKIMARU_WALL_THROW_END 18

/** Task_YukimaruWallThrow, 0x080724BC: a frame of Yukimaru on a wall's right side throwing, kept still where it stopped.
 *  On the 4th frame its snowball leaves its hand 10 pixels to its right, thrown right, and on the 18th it
 *  climbs again. It goes once its place and its sprite are both off the screen, and when the player beats it. */
void Task_YukimaruWallThrow(void) {
  struct YukimaruWall *yukimaru = TASK_DATA(gCurTask);
  struct Sprite *s = &yukimaru->s;
  struct Sprite *s2 = &yukimaru->s2;
  struct MapEntity *me = yukimaru->base.me;
  s16 placeX, placeY;
  s32 farX, farY;
  s16 worldY, worldX;

  placeX = TO_WORLD_POS(yukimaru->base.meX, yukimaru->base.regionX);
  placeY = TO_WORLD_POS(me->y, yukimaru->base.regionY);

  // its place again, kept whole for the check of how far it is from the camera
  farX = placeX;
  farY = placeY;

  worldX = placeX + yukimaru->wallX;
  worldY = placeY + (yukimaru->walked >> 8);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y;

  yukimaru->throwTimer++;
  if (yukimaru->throwTimer == YUKIMARU_WALL_LET_GO) {
    CreateSnowball2(worldX + SNOWBALL_RIGHT, worldY, 1);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(farX, farY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, yukimaru->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (yukimaru->throwTimer == YUKIMARU_WALL_THROW_END) {
    s->variant = YUKIMARU_WALKING;
    s2->variant = YUKIMARU_WALKING;
    gCurTask->main = CODE(Task_YukimaruWall);
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  s2->frameFlags |= SPRITE_FLIP_Y;
  DisplaySprite(s2);
  s2->frameFlags &= ~SPRITE_FLIP_Y;
}

// the snowball's sprite, in the fixed slot its tiles are loaded into
#define SNOWBALL_DEST ((void *)0x06012580)
#define ANIM_SNOWBALL 0x1AB
// how fast a snowball thrown across goes, in pixels a frame, and how much gravity pulls it down a frame, in
// 256ths of a pixel a frame
#define SNOWBALL_ACROSS 3
#define SNOWBALL_GRAVITY 23
// how far past the screen's sides and top, and below its bottom, a snowball goes before it's gone, in pixels
#define SNOWBALL_MARGIN 20

/** A snowball thrown across: its sprite, where it was thrown from four times over, which nothing reads, how
 *  fast it goes left (right when less than none), and how fast it falls. */
struct WallSnowball {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s16 x4;
  /* 0x32 */ s16 speedLeft;
  /* 0x34 */ s16 speedY;
  /* 0x36 */ s16 filler36;
};

/** CreateSnowball2, 0x0807266C: a snowball thrown across from a place in the stage, in pixels, right or left:
 *  its sprite in its fixed slot in video memory, drawn first with no priority, going 3 pixels a frame. */
void CreateSnowball2(s16 x, s16 y, u8 right) {
  struct Task *t = TaskCreate(CODE(Task_Snowball2), sizeof(struct WallSnowball), 0x3000, 0, NULL);
  struct WallSnowball *snowball = TASK_DATA(t);
  struct Sprite *s = &snowball->s;

  snowball->speedY = 0;
  if (right) {
    snowball->speedLeft = -SNOWBALL_ACROSS;
  } else {
    snowball->speedLeft = SNOWBALL_ACROSS;
  }
  snowball->x4 = x * 4;

  s->x = x - 8;
  s->y = y;

  s->graphics.dest = SNOWBALL_DEST;
  s->oamFlags = SPRITE_OAM_ORDER(1);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SNOWBALL;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0;

  UpdateSpriteAnimation(s);
}

/** Task_Snowball2, 0x08072724: a snowball thrown across, falling faster by gravity a frame, hurting a player
 *  it touches. Its sprite keeps its place in the stage between frames, and is put on the screen only to be
 *  drawn. It's gone once it's well off the screen. */
void Task_Snowball2(void) {
  struct WallSnowball *snowball = TASK_DATA(gCurTask);
  struct Sprite *s = &snowball->s;
  s16 worldX, worldY;

  s->x -= snowball->speedLeft;

  snowball->speedY += SNOWBALL_GRAVITY;
  s->y += snowball->speedY >> 8;

  worldX = s->x;
  worldY = s->y;

  Coll_Player_Projectile(s, worldX, worldY);

  s->x -= gStageCamera.x;
  s->y -= gStageCamera.y;

  if ((u16)(s->x + SNOWBALL_MARGIN) > 276 || s->y + SNOWBALL_MARGIN < 0 || s->y > 240) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s->x = worldX;
  s->y = worldY;
}

/** TaskDestructor_YukimaruWall, 0x080727BC: Yukimaru on a wall gone, both halves' tiles given back. */
void TaskDestructor_YukimaruWall(struct Task *t) {
  struct YukimaruWall *yukimaru = TASK_DATA(t);

  VramFree(yukimaru->s.graphics.dest);
  VramFree(yukimaru->s2.graphics.dest);
}

/** Task_YukimaruWallLeft, 0x08071E90: the snowman climbing the wall on its right, looking left: it turns at each end
 *  of its stretch and throws once the player is level with it on its left. */
void Task_YukimaruWallLeft(void)
{
  struct YukimaruWall *yukimaru = TASK_DATA(gCurTask);
  struct Sprite *s = &yukimaru->s;
  struct Sprite *s2 = &yukimaru->s2;
  struct MapEntity *me = yukimaru->base.me;
  s16 worldX, worldY;
  s32 worldX2, worldY2;
  s16 deltaX, deltaY;

  worldX = TO_WORLD_POS(yukimaru->base.meX, yukimaru->base.regionX);
  worldY = TO_WORLD_POS(me->y, yukimaru->base.regionY);

  worldX2 = worldX;
  worldY2 = worldY;

  yukimaru->walked += yukimaru->speed;

  deltaY = worldY + (yukimaru->walked >> 8);
  deltaX = worldX + yukimaru->wallX;

  s->x = deltaX - gStageCamera.x;
  s->y = deltaY - gStageCamera.y;

  s2->x = deltaX - gStageCamera.x;
  s2->y = deltaY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX2, worldY2) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, yukimaru->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, deltaX, deltaY)) {
    TaskDestroy(gCurTask);
    return;
  }

  yukimaru->wallX += EntitySensorCast(deltaX, deltaY, 1, +8, NULL, CODE(GetTileWidthAndRotation));

  if ((yukimaru->walked >> 8) <= ((s8)me->d[1]) * 8) {
    yukimaru->speed = YUKIMARU_SPEED;
  } else if ((yukimaru->walked >> 8) >= ((s8)me->d[1] + me->d[3]) * 8) {
    yukimaru->speed = -YUKIMARU_SPEED;
  } else if (yukimaru->reload != 0) {
    yukimaru->reload--;
  } else {
    if (((gStagePlayer.x >> 8) <= deltaX) && ((gStagePlayer.y >> 8) <= deltaY + 8) && (deltaY - 8 <= (gStagePlayer.y >> 8))) {
      yukimaru->reload = YUKIMARU_WALL_RELOAD;
      yukimaru->throwTimer = 0;
      s->variant = YUKIMARU_THROWING;
      s2->variant = YUKIMARU_THROWING;
      gCurTask->main = CODE(Task_YukimaruWallLeftThrow);
    }
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  s2->frameFlags |= SPRITE_FLIP_Y;
  DisplaySprite(s2);
  s2->frameFlags &= ~SPRITE_FLIP_Y;
}

/** Task_YukimaruWallLeftThrow, 0x080720C8: its throw to the left: the snowball leaves on the 4th frame, and it climbs
 *  again after 18. */
void Task_YukimaruWallLeftThrow(void)
{
  struct YukimaruWall *yukimaru = TASK_DATA(gCurTask);
  struct Sprite *s = &yukimaru->s;
  struct Sprite *s2 = &yukimaru->s2;
  struct MapEntity *me = yukimaru->base.me;
  s16 worldX, worldY;
  s32 worldX2, worldY2;
  s16 deltaX, deltaY;

  worldX = TO_WORLD_POS(yukimaru->base.meX, yukimaru->base.regionX);
  worldY = TO_WORLD_POS(me->y, yukimaru->base.regionY);

  worldX2 = worldX;
  worldY2 = worldY;

  deltaX = worldX + yukimaru->wallX;
  deltaY = worldY + (yukimaru->walked >> 8);

  s->x = deltaX - gStageCamera.x;
  s->y = deltaY - gStageCamera.y;

  s2->x = deltaX - gStageCamera.x;
  s2->y = deltaY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX2, worldY2) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, yukimaru->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, deltaX, deltaY)) {
    TaskDestroy(gCurTask);
    return;
  }

  yukimaru->throwTimer++;

  if (yukimaru->throwTimer == YUKIMARU_WALL_LET_GO) {
    CreateSnowball2(deltaX - SNOWBALL_RIGHT, deltaY, 0);
  }

  if (yukimaru->throwTimer == YUKIMARU_WALL_THROW_END) {
    s->variant = YUKIMARU_WALKING;
    s2->variant = YUKIMARU_WALKING;
    gCurTask->main = CODE(Task_YukimaruWallLeft);
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  s2->frameFlags |= SPRITE_FLIP_Y;
  DisplaySprite(s2);
  s2->frameFlags &= ~SPRITE_FLIP_Y;
}
