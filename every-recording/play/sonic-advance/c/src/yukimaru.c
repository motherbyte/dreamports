// Yukimaru: a snowman on Ice Mountain that walks to and fro and throws snowballs up at the player, which arc
// up and fall, hurting whoever they touch.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "yukimaru.h"
#include "extra_hooks.h"

u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));

// the snowball's sprite, in the fixed slot its tiles are loaded into
#define SNOWBALL_DEST ((void *)0x06012580)
#define ANIM_SNOWBALL 0x1AB
// how fast the snowball is thrown up, and how much gravity slows it a frame, in 256ths of a pixel a frame
#define SNOWBALL_THROW (-0x500)
#define SNOWBALL_GRAVITY 40
// how far past the screen's sides and top, and below its bottom, a snowball goes before it's gone, in pixels
#define SNOWBALL_MARGIN 20

/** A snowball thrown up: its sprite, where it was thrown from four times over, and how fast it falls. */
struct Snowball {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s16 x4;
  /* 0x32 */ s16 unk32;
  /* 0x34 */ s16 speedY;
  /* 0x36 */ s16 filler36;
};

/** CreateSnowball, 0x08071AE4: a snowball thrown up from a place in the stage, in pixels: its sprite in its
 *  fixed slot in video memory, drawn first with no priority, thrown up at 5 pixels a frame. */
void CreateSnowball(s16 x, s16 y) {
  struct Task *t = TaskCreate(CODE(Task_Snowball), sizeof(struct Snowball), 0x3000, 0, NULL);
  struct Snowball *snowball = TASK_DATA(t);
  struct Sprite *s = &snowball->s;

  s16 x4 = x * 4;

  snowball->speedY = SNOWBALL_THROW;
  snowball->unk32 = 0;
  snowball->x4 = x4;
#ifndef MATCHING
  // The Bug fixes extra keeps where it was thrown from, in pixels, in the task's spare number, which nothing else
  // reads (see Task_Snowball).
  if (sa_fixes_on()) snowball->filler36 = x;
#endif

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

/** Task_Snowball, 0x08071B94: a snowball thrown up, slowing by gravity a frame, hurting a player it touches.
 *  Its sprite keeps its place in the stage between frames, and is put on the screen only to be drawn. It's gone
 *  once it's well off the screen. */
void Task_Snowball(void) {
  struct Snowball *snowball = TASK_DATA(gCurTask);
  struct Sprite *s = &snowball->s;
  s16 worldX, worldY;

  s->x = snowball->x4 / 4;
#ifndef MATCHING
  // The Bug fixes extra: the snowball stays where it was thrown from, where the original keeps that place four
  // times over in 16 bits, which far along an act comes back as another place (yukimaru.js snowballUp).
  if (sa_fixes_on() && (s16)(snowball->filler36 * 4) == snowball->x4) s->x = snowball->filler36;
#endif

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

// its sprite and the tiles it takes, each half of it
#define ANIM_YUKIMARU 422
#define TILES_YUKIMARU 8
// its sprite's animations: throwing, and walking
#define YUKIMARU_THROWING 0
#define YUKIMARU_WALKING 1
// the mirrored half drawn turned the other way round
#define SPRITE_FLIP_X 0x400
// how far it walks a frame, in 256ths of a pixel, and the frames before it can throw again
#define YUKIMARU_SPEED 0xA0
#define YUKIMARU_RELOAD 60
// where its snowball leaves from, in pixels above it, and its throw's frames: the snowball on the fourth, walking on at the thirteenth
#define SNOWBALL_ABOVE 18
#define THROW_SPAWNS 4
#define THROW_ENDS 13

/** Yukimaru on the ground: its entity twice over, for its sprite and the mirrored copy it is drawn with, and how
 *  far it has walked from its place, how far the ground has moved it up or down, its speed, the frames of its
 *  throw, and the frames before it can throw again. */
struct Yukimaru {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct SpriteBase base2;
  /* 0x48 */ struct Sprite s2;
  /* 0x78 */ s16 speed;
  /* 0x7A */ s16 walked;
  /* 0x7C */ s16 groundY;
  /* 0x7E */ s16 throwTimer;
  /* 0x80 */ s16 reload;
};

/** CreateEntity_Yukimaru, 0x080714C4: Yukimaru's task for its entity, walking left, and its two sprites where it
 *  is in the stage, each with its own tiles: the plain one drawn first, and the mirrored one drawn over it turned
 *  the other way round. */
void CreateEntity_Yukimaru(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Yukimaru), sizeof(struct Yukimaru), 0x2000, 0, CODE(TaskDestructor_Yukimaru));
  struct Yukimaru *yukimaru = TASK_DATA(t);
  struct Sprite *s = &yukimaru->s;
  struct Sprite *s2;

  yukimaru->base.regionX = regionX;
  yukimaru->base.regionY = regionY;
  yukimaru->base.me = me;
  yukimaru->base.meX = me->x;
  yukimaru->base.id = id;

  yukimaru->speed = -YUKIMARU_SPEED;
  yukimaru->walked = 0;
  yukimaru->groundY = 0;
  yukimaru->throwTimer = 0;
  yukimaru->reload = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_YUKIMARU);
  s->oamFlags = 0;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_YUKIMARU;
  s->variant = YUKIMARU_WALKING;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);

  yukimaru->base2.regionX = regionX;
  yukimaru->base2.regionY = regionY;
  yukimaru->base2.me = me;
  yukimaru->base2.meX = me->x;
  yukimaru->base2.id = id;

  yukimaru->speed = -YUKIMARU_SPEED;
  yukimaru->walked = 0;
  yukimaru->groundY = 0;
  yukimaru->throwTimer = 0;

  s2 = &yukimaru->s2;
  s2->x = TO_WORLD_POS(me->x, regionX);
  s2->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s2->graphics.dest = VramMalloc(TILES_YUKIMARU);
  s2->oamFlags = SPRITE_OAM_ORDER(18);
  s2->graphics.size = 0;
  s2->graphics.anim = ANIM_YUKIMARU;
  s2->variant = YUKIMARU_WALKING;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant = 0xFF;
  s2->animSpeed = SPRITE_ANIM_SPEED_1;
  s2->palId = 0;
  s2->hitboxes[0].index = -1;
  s2->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s2);
}

/** Task_Yukimaru, 0x080716C0: Yukimaru walking along its stretch, kept on the ground. At either end it turns,
 *  and in between, once it can throw again, the player over it within 8 pixels across makes it stop to throw.
 *  It goes once its place and its sprite are both off the screen, and when the player beats it. */
void Task_Yukimaru(void) {
  struct Yukimaru *yukimaru = TASK_DATA(gCurTask);
  struct Sprite *s = &yukimaru->s;
  struct Sprite *s2 = &yukimaru->s2;
  struct MapEntity *me = yukimaru->base.me;
  s16 placeX, placeY;
  s32 fromX, fromY;
  u8 rotation;
  s16 worldX, worldY;

  placeX = TO_WORLD_POS(yukimaru->base.meX, yukimaru->base.regionX);
  placeY = TO_WORLD_POS(me->y, yukimaru->base.regionY);

  fromX = placeX;
  fromY = placeY;

  yukimaru->walked += yukimaru->speed;

  worldX = fromX + (yukimaru->walked >> 8);
  worldY = fromY - 6 + yukimaru->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, yukimaru->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  yukimaru->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

  if ((yukimaru->walked >> 8) <= (s8)me->d[0] * 8) {
    yukimaru->speed = YUKIMARU_SPEED;
  } else if ((yukimaru->walked >> 8) >= ((s8)me->d[0] + me->d[2]) * 8) {
    yukimaru->speed = -YUKIMARU_SPEED;
  } else if (yukimaru->reload != 0) {
    yukimaru->reload--;
  } else if ((gStagePlayer.y >> 8) <= worldY && worldX + 8 >= (gStagePlayer.x >> 8)
             && worldX - 8 <= (gStagePlayer.x >> 8)) {
    yukimaru->reload = YUKIMARU_RELOAD;
    yukimaru->throwTimer = 0;
    s->variant = YUKIMARU_THROWING;
    s2->variant = YUKIMARU_THROWING;
    gCurTask->main = CODE(Task_YukimaruThrow);
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  s2->frameFlags |= SPRITE_FLIP_X;
  DisplaySprite(s2);
  s2->frameFlags &= ~SPRITE_FLIP_X;
}

/** Task_YukimaruThrow, 0x08071904: Yukimaru throwing where it stopped, kept on the ground, its snowball leaving
 *  on the fourth frame, and walking on after the thirteenth. It goes as when walking, off the screen or beaten. */
void Task_YukimaruThrow(void) {
  struct Yukimaru *yukimaru = TASK_DATA(gCurTask);
  struct Sprite *s = &yukimaru->s;
  struct Sprite *s2 = &yukimaru->s2;
  struct MapEntity *me = yukimaru->base.me;
  s16 placeX, placeY;
  s32 fromX, fromY;
  u8 rotation;
  s16 worldX, worldY;

  placeX = TO_WORLD_POS(yukimaru->base.meX, yukimaru->base.regionX);
  placeY = TO_WORLD_POS(me->y, yukimaru->base.regionY);

  fromX = placeX;
  fromY = placeY;

  worldX = fromX + (yukimaru->walked >> 8);
  worldY = fromY - 6 + yukimaru->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, yukimaru->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  yukimaru->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

  if (++yukimaru->throwTimer == THROW_SPAWNS) {
    CreateSnowball(worldX, worldY - SNOWBALL_ABOVE);
  }
  if (yukimaru->throwTimer == THROW_ENDS) {
    s->variant = YUKIMARU_WALKING;
    s2->variant = YUKIMARU_WALKING;
    gCurTask->main = CODE(Task_Yukimaru);
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  s2->frameFlags |= SPRITE_FLIP_X;
  DisplaySprite(s2);
  s2->frameFlags &= ~SPRITE_FLIP_X;
}

/** TaskDestructor_Yukimaru, 0x08071C30: Yukimaru gone, both halves' tiles given back. */
void TaskDestructor_Yukimaru(struct Task *t) {
  struct Yukimaru *yukimaru = TASK_DATA(t);

  VramFree(yukimaru->s.graphics.dest);
  VramFree(yukimaru->s2.graphics.dest);
}
