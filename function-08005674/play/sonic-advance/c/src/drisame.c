// Drisame: a fish frozen in a block of ice on Ice Mountain. It waits in its block until the player comes near
// on its left or right, then the block shatters and the fish darts straight at where he was.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "drisame.h"
#include "extra_hooks.h"

void *memcpy(void *dest, const void *src, unsigned int n);

// the block's sprites and the tiles each takes
#define ANIM_DRISAME_ICE_LARGE 579
#define TILES_DRISAME_ICE_LARGE 4
#define ANIM_DRISAME_ICE_SMALL 580
#define TILES_DRISAME_ICE_SMALL 1
#define ANIM_DRISAME_ICE_WHOLE 573
#define TILES_DRISAME_ICE_WHOLE 28
// the pieces, thrown up at two speeds in 256ths of a pixel a frame, falling 20 a frame faster
#define PIECE_THROW_UP_FIRST (-256)
#define PIECE_THROW_UP_SECOND (-336)
#define PIECE_GRAVITY 20
// how many frames the pieces fly for
#define SHATTER_FRAMES 30

/** Drisame's ice block: its whole sprite and the two sprites its pieces are drawn with, where it was made,
 *  where its four pieces are and how fast they go, in quarter pixels across and 256ths up, and whether the
 *  fish has broken out of it. */
struct DrisameIceBlock {
  /* 0x00 */ struct Sprite large;
  /* 0x30 */ struct Sprite small;
  /* 0x60 */ struct Sprite whole;
  /* 0x90 */ s16 spawnX;
  /* 0x92 */ s16 spawnY;
  /* 0x94 */ s16 pieceX[4];
  /* 0x9C */ s16 pieceY[4];
  /* 0xA4 */ s16 pieceQX[4];
  /* 0xAC */ s16 pieceVX[4];
  /* 0xB4 */ s16 pieceVY[4];
  /* 0xBC */ u8 shatterTimer;
  /* 0xBD */ u8 shattered;
  /* 0xBE */ u8 fillerBE[192 - 0xBE];
};

/** CreateIceBlock, 0x08072C84: Drisame's block at a place in the stage, in pixels: its whole sprite in the
 *  middle and its four pieces around it, each half with its own tiles, drawn tenth with priority 1. */
struct Task *CreateIceBlock(u16 x, u16 y) {
  s8 offsets[4][2];
  struct Task *t;
  struct Sprite *large, *small, *whole;
  s16 sx, sy;
  struct DrisameIceBlock *block;
  u8 i;

  memcpy(offsets, (const void *)0x086C8C18, sizeof(offsets));

  t = TaskCreate(CODE(Task_DrisameIceBlock), sizeof(struct DrisameIceBlock), 0x3000, 0, CODE(TaskDestructor_IceBlock));
  // kept on one line so stack.mjs pairs r7's writer (block = TASK_DATA(t)) with large for VramMalloc's pushed r7
  block = TASK_DATA(t); large = &block->large;
  small = &block->small;
  whole = &block->whole;

  block->spawnX = x;
  block->spawnY = y;
  block->shatterTimer = 0;
  block->shattered = 0;

  sx = (s16)x;
  sy = (s16)y;

  for (i = 0; i < 2; i++) {
    block->pieceVY[i] = PIECE_THROW_UP_FIRST;
    if (i & 1) {
      block->pieceVX[i] = -2;
    } else {
      block->pieceVX[i] = 3;
    }
    block->pieceQX[i] = ((sx + offsets[i][0]) << 2);
    block->pieceX[i] = sx + offsets[i][0];
    block->pieceY[i] = sy + offsets[i][1];
  }

  for (; i < 4; i++) {
    block->pieceVY[i] = PIECE_THROW_UP_SECOND;
    if (i & 1) {
      block->pieceVX[i] = 2;
    } else {
      block->pieceVX[i] = -3;
    }
    block->pieceQX[i] = ((sx + offsets[i][0]) << 2);
    block->pieceX[i] = sx + offsets[i][0];
    block->pieceY[i] = sy + offsets[i][1];
  }

  large->y = y;
  large->x = x;
  large->graphics.dest = VramMalloc(TILES_DRISAME_ICE_LARGE);
  large->oamFlags = SPRITE_OAM_ORDER(10);
  large->graphics.size = 0;
  large->graphics.anim = ANIM_DRISAME_ICE_LARGE;
  large->variant = 0;
  large->animCursor = 0;
  large->qAnimDelay = 0;
  large->prevVariant = 0xFF;
  large->animSpeed = SPRITE_ANIM_SPEED_1;
  large->palId = 0;
  large->hitboxes[0].index = -1;
  large->frameFlags = SPRITE_PRIORITY(1);

  small->y = y;
  small->x = x;
  small->graphics.dest = VramMalloc(TILES_DRISAME_ICE_SMALL);
  small->oamFlags = SPRITE_OAM_ORDER(10);
  small->graphics.size = 0;
  small->graphics.anim = ANIM_DRISAME_ICE_SMALL;
  small->variant = 0;
  small->animCursor = 0;
  small->qAnimDelay = 0;
  small->prevVariant = 0xFF;
  small->animSpeed = SPRITE_ANIM_SPEED_1;
  small->palId = 0;
  small->hitboxes[0].index = -1;
  small->frameFlags = SPRITE_PRIORITY(1);

  whole->y = y;
  whole->x = x;
  whole->graphics.dest = VramMalloc(TILES_DRISAME_ICE_WHOLE);
  whole->oamFlags = SPRITE_OAM_ORDER(10);
  whole->graphics.size = 0;
  whole->graphics.anim = ANIM_DRISAME_ICE_WHOLE;
  whole->variant = 0;
  whole->animCursor = 0;
  whole->qAnimDelay = 0;
  whole->prevVariant = 0xFF;
  whole->animSpeed = SPRITE_ANIM_SPEED_1;
  whole->palId = 0;
  whole->hitboxes[0].index = -1;
  whole->frameFlags = SPRITE_PRIORITY(1);
  return t;
}

/** Task_DrisameIceBlock, 0x08072F78: Drisame's block whole, where it was made, until the fish breaks out of
 *  it: then its pieces take over from the next frame, this frame still drawing it whole. Gone once its place
 *  and its sprite are both off the screen. */
void Task_DrisameIceBlock(void) {
  struct DrisameIceBlock *block = TASK_DATA(gCurTask);
  struct Sprite *s = &block->whole;
  s16 spawnX = block->spawnX;
  s16 spawnY = block->spawnY;

  s->x = (u16)spawnX - gStageCamera.x;
  s->y = block->spawnY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(spawnX, spawnY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (block->shattered) {
    gCurTask->main = CODE(Task_DrisameIceBlockShatter);
  }

  UpdateSpriteAnimation(s);
  s->x = spawnX - gStageCamera.x;
  s->y = spawnY - gStageCamera.y;
  DisplaySprite(s);
}

/** Task_DrisameIceBlockShatter, 0x0807306C: Drisame's block in pieces, each piece moving only two frames in
 *  every four, barriers drawn large and small in turn. Gone after thirty frames. */
void Task_DrisameIceBlockShatter(void) {
  struct DrisameIceBlock *block = TASK_DATA(gCurTask);
  struct Sprite *large = &block->large;
  struct Sprite *small = &block->small;
  s32 i;

  if ((s8)(++block->shatterTimer) > SHATTER_FRAMES - 1) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(large);
  UpdateSpriteAnimation(small);

  if ((block->shatterTimer & 2) == 0) return;

  for (i = 0; i < 4; i++) {
    block->pieceQX[i] += block->pieceVX[i];
    block->pieceX[i] = block->pieceQX[i] / 4;
    block->pieceVY[i] += PIECE_GRAVITY;
    block->pieceY[i] += block->pieceVY[i] >> 8;
    if (i & 1) {
      large->x = block->pieceX[i] - gStageCamera.x;
      large->y = block->pieceY[i] - gStageCamera.y;
      DisplaySprite(large);
    } else {
      small->x = block->pieceX[i] - gStageCamera.x;
      small->y = block->pieceY[i] - gStageCamera.y;
      DisplaySprite(small);
    }
  }
}

/** TaskDestructor_IceBlock, 0x080731C8: the block gone, all three sprites' tiles given back. */
void TaskDestructor_IceBlock(struct Task *t) {
  struct DrisameIceBlock *block = TASK_DATA(t);

  VramFree(block->large.graphics.dest);
  VramFree(block->small.graphics.dest);
  VramFree(block->whole.graphics.dest);
}

// Drisame's sprite and the tiles it takes
#define ANIM_DRISAME 424
#define TILES_DRISAME 10
// Drisame's sprite drawn the other way round, as it darts right
#define SPRITE_FLIP_X 0x400
// how near the player has to be for Drisame to dart at him, in pixels squared
#define DRISAME_NEAR 0x18FF
// the divisor of its dart's speed, by the sine table's full values
#define DRISAME_SPEED_DIV 35

s16 sa2__sub_8004418(s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);
s32 Div(s32 num, s32 denom);
extern const s16 gSineTable[];
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);

/** Drisame: its entity and sprite, how fast it darts across and down, where it is against its block in 256ths
 *  of a pixel, where its block is in the stage, and its block's task. */
struct Drisame {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 velX;
  /* 0x40 */ s32 velY;
  /* 0x44 */ s32 qx;
  /* 0x48 */ s32 qy;
  /* 0x4C */ s32 spawnX;
  /* 0x50 */ s32 spawnY;
  /* 0x54 */ struct Task *blockTask;
};

/** CreateEntity_Drisame, 0x080727D8: Drisame's task for its entity, waiting in its block where it is in the
 *  stage, its sprite drawn eleventh with priority 1, and its block made under it. */
void CreateEntity_Drisame(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_DrisameWait), sizeof(struct Drisame), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  struct Drisame *drisame = TASK_DATA(t);
  struct Sprite *s = &drisame->s;

  drisame->base.regionX = regionX;
  drisame->base.regionY = regionY;
  drisame->base.me = me;
  drisame->base.meX = me->x;
  drisame->base.id = id;

  drisame->velX = 0;
  drisame->velY = 0;
  drisame->qx = 0;
  drisame->qy = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_DRISAME);
  s->oamFlags = SPRITE_OAM_ORDER(11);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_DRISAME;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(1);
  UpdateSpriteAnimation(s);

  drisame->blockTask = CreateIceBlock(s->x, s->y);
}

#define ABS(n) ((n) >= 0 ? (n) : -(n))

/** Task_DrisameWait, 0x080728E8: Drisame waiting in its block where it was left. When the player comes near
 *  it on its left or its right, it shatters its ice block and darts straight at where the player was, turned
 *  the way it darts; below and above it keeps waiting. It goes when its place and its sprite are both off
 *  the screen, and when the player beats it. */
void Task_DrisameWait(void) {
  struct Drisame *drisame = TASK_DATA(gCurTask);
  struct MapEntity *me = drisame->base.me;
  struct Sprite *s = &drisame->s;
  s32 angle;
  s32 dx, dy;
  s16 spawnX = TO_WORLD_POS(drisame->base.meX, drisame->base.regionX);
  s16 spawnY = TO_WORLD_POS(me->y, drisame->base.regionY);

  drisame->spawnX = spawnX;
  drisame->spawnY = spawnY;
  s->x = spawnX - gStageCamera.x;
  s->y = spawnY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(spawnX, spawnY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, drisame->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  dy = (gStagePlayer.y >> 8) - spawnY;
  dx = (gStagePlayer.x >> 8) - spawnX;
  angle = sa2__sub_8004418(dy, dx) & 0x3FF;

  if ((u16)(angle - 385) <= 254
      && ((gStagePlayer.y >> 8) - spawnY) * ((gStagePlayer.y >> 8) - spawnY)
             + ((gStagePlayer.x >> 8) - spawnX) * ((gStagePlayer.x >> 8) - spawnX)
                 <= DRISAME_NEAR) {
    ((struct DrisameIceBlock *)TASK_DATA(drisame->blockTask))->shattered = 1;
    s->frameFlags &= ~SPRITE_FLIP_X;
    if (Div(gSineTable[angle + 256], DRISAME_SPEED_DIV) < 0) {
      drisame->velX = Div(gSineTable[angle + 256], DRISAME_SPEED_DIV);
    } else {
      drisame->velX = -Div(gSineTable[angle + 256], DRISAME_SPEED_DIV);
    }
    drisame->velY = Div(gSineTable[angle], DRISAME_SPEED_DIV);
    drisame->qx = 0;
    drisame->qy = 0;
    gCurTask->main = CODE(Task_DrisameDart);
  }

  if ((u16)(angle - 128) > 768
      && ((gStagePlayer.y >> 8) - spawnY) * ((gStagePlayer.y >> 8) - spawnY)
             + ((gStagePlayer.x >> 8) - spawnX) * ((gStagePlayer.x >> 8) - spawnX)
                 <= DRISAME_NEAR) {
    ((struct DrisameIceBlock *)TASK_DATA(drisame->blockTask))->shattered = 1;
    s->frameFlags |= SPRITE_FLIP_X;
    drisame->velX = Div(gSineTable[angle + 256], DRISAME_SPEED_DIV);
    drisame->velY = Div(gSineTable[angle], DRISAME_SPEED_DIV);
    drisame->qx = 0;
    drisame->qy = 0;
    gCurTask->main = CODE(Task_DrisameDart);
  }

  if (Coll_Player_Enemy_Attack(s, spawnX, spawnY)) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_DrisameDart, 0x08072B70: Drisame darting straight at where the player was, about 1.8 pixels a frame, and
 *  keeping going. It goes once its place and its sprite are both off the screen - its place's across tested
 *  for its down as well, as the original does - and when the player beats it. */
void Task_DrisameDart(void) {
  struct Drisame *drisame = TASK_DATA(gCurTask);
  struct Sprite *s = &drisame->s;
  struct MapEntity *me = drisame->base.me;
  s16 placeX, placeY;
  s16 worldX, worldY;

  drisame->qx += drisame->velX;
  drisame->qy += drisame->velY;

  placeX = TO_WORLD_POS(drisame->base.meX, drisame->base.regionX);
  placeY = TO_WORLD_POS(me->y, drisame->base.regionY);

  worldX = placeX + (drisame->qx >> 8);
  worldY = placeY + (drisame->qy >> 8);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

#ifndef MATCHING
  // with the bugs fixed its place's down is tested for its down, where the cartridge tests its place's across again
  // (drisame.js)
  if (sa_fixes_on()) {
    if (IS_OUT_OF_DISPLAY_RANGE(placeX, placeY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, drisame->base.meX);
      TaskDestroy(gCurTask);
      return;
    }
  } else
#endif
  if (IS_OUT_OF_DISPLAY_RANGE(placeX, drisame->spawnX) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, drisame->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}
