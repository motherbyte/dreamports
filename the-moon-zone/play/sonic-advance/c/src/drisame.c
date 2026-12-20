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
#include "time.h"

void *memcpy(void *dest, const void *src, unsigned int n);

#ifndef MATCHING
// the console's time for memcpy's byte by byte copy of 8 bytes from the cartridge to the stack, and back
#define MEMCPY8_TIME()                                                                                 \
  do {                                                                                                 \
    int k_;                                                                                            \
    TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305u);                                                         \
    TIME(0x0809B304, 0x0809B30E, 0x0809B311u);                                                         \
    for (k_ = 0; k_ < 8; k_++) TIME(0x0809B310, 0x0809B31C, k_ < 7 ? 0x0809B311u : 0x0809B31Fu, ROM, IW); \
    TIME(0x0809B31E, 0x0809B320, BACK);                                                                \
  } while (0)
// the console's time for the BIOS's division, called through 0x080997E4, and back
#define DIV_TIME(num, denom)                                                                                     \
  do {                                                                                                           \
    if (gba_clock_swi(0x080997E4, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK); \
  } while (0)
// CreateIceBlock's words in its frame, as the original's code stores them, where the stack's copy of the C writes none
// (kit/gba/c/stack.h): its task and, for its loops and its three sprites, the place and the fields it reads through
// them, from where its frame starts, below its eight pushes
#include "stack.h"
#define ICE_FRAME(at, value) gba_stack_store((at), (u32)(value), 4)
#define ICE_FRAME_AT(at, pointer, offset) ICE_FRAME((at), gba_stack_address((uint32_t)(uintptr_t)(pointer)) + (offset))
#else
#define MEMCPY8_TIME()
#define DIV_TIME(num, denom)
#endif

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

  TIME(0x08072C84, 0x08072CA4, 0x0809B2C5u);
  memcpy(offsets, (const void *)0x086C8C18, sizeof(offsets));
  MEMCPY8_TIME();

  TIME(0x08072CA6, 0x08072CB6, 0x08001589u);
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

  TIME(0x08072CB8, 0x08072D2A, 0x08072D2Du, IW, IW, IW, IW, IW, IW, IW);
  for (i = 0; i < 2; i++) {
    block->pieceVY[i] = PIECE_THROW_UP_FIRST;
    TIME(0x08072D2C, 0x08072D42, (i & 1) ? 0x08072D45u : 0x08072D79u, IW);
    if (i & 1) {
      block->pieceVX[i] = -2;
      TIME(0x08072D44, 0x08072D4E, 0x08072D81u, IW);
    } else {
      block->pieceVX[i] = 3;
      TIME(0x08072D78, 0x08072D7E, 0x08072D81u, IW);
    }
    block->pieceQX[i] = ((sx + offsets[i][0]) << 2);
    block->pieceX[i] = sx + offsets[i][0];
    block->pieceY[i] = sy + offsets[i][1];
    TIME(0x08072D80, 0x08072DC6, i == 0 ? 0x08072D2Du : 0x08072DC9u, IW, IW, IW, IW, IW, IW);
  }

  TIME(0x08072DC8, 0x08072E20, 0x08072E23u);
  for (; i < 4; i++) {
    block->pieceVY[i] = PIECE_THROW_UP_SECOND;
    TIME(0x08072E22, 0x08072E34, (i & 1) ? 0x08072E37u : 0x08072E49u, IW);
    if (i & 1) {
      block->pieceVX[i] = 2;
      TIME(0x08072E36, 0x08072E3C, 0x08072E4Fu, IW);
    } else {
      block->pieceVX[i] = -3;
      TIME(0x08072E48, 0x08072E4C, 0x08072E4Fu, IW);
    }
    block->pieceQX[i] = ((sx + offsets[i][0]) << 2);
    block->pieceX[i] = sx + offsets[i][0];
    block->pieceY[i] = sy + offsets[i][1];
    TIME(0x08072E4E, 0x08072E88, i < 3 ? 0x08072E23u : 0x08072E8Bu, IW, IW, IW, IW, IW, IW);
  }
#ifndef MATCHING
  ICE_FRAME_AT(20, t, 0);
  ICE_FRAME(100, gba_stack_sp() + 5);
  ICE_FRAME_AT(96, block, 0xB4);
  ICE_FRAME_AT(92, block, 0xA4);
  ICE_FRAME(28, (u32)x << 16);
  ICE_FRAME(24, (s32)(s16)y);
  ICE_FRAME_AT(76, block, 0x94);
  ICE_FRAME_AT(88, block, 0x9C);
  ICE_FRAME(32, (u32)y << 16);
  ICE_FRAME_AT(36, block, 0x20);
  ICE_FRAME_AT(40, block, 0x21);
  ICE_FRAME_AT(48, block, 0x22);
  ICE_FRAME_AT(72, block, 0x25);
  ICE_FRAME_AT(44, block, 0x50);
  ICE_FRAME_AT(52, block, 0x51);
  ICE_FRAME_AT(60, block, 0x52);
  ICE_FRAME_AT(80, block, 0x55);
  ICE_FRAME_AT(56, block, 0x80);
  ICE_FRAME_AT(64, block, 0x81);
  ICE_FRAME_AT(68, block, 0x82);
  ICE_FRAME_AT(84, block, 0x85);
#endif

  TIME(0x08072E8A, 0x08072E9E, 0x08006B55u, IW, IW, IW, IW);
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
  TIME(0x08072EA0, 0x08072EE6, 0x08006B55u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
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
  TIME(0x08072EE8, 0x08072F2C, 0x08006B55u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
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
  TIME(0x08072F2E, 0x08072F70, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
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

  TIME(0x08072F78, 0x08072FBE, spawnX > gStageCamera.x + 368 ? 0x08072FE5u : 0x08072FC1u, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
#ifndef MATCHING
  if (spawnX <= gStageCamera.x + 368) {
    TIME(0x08072FC0, 0x08072FC6, spawnX < gStageCamera.x - 128 ? 0x08072FE5u : 0x08072FC9u);
    if (spawnX >= gStageCamera.x - 128) {
      TIME(0x08072FC8, 0x08072FDA, spawnY > gStageCamera.y + 288 ? 0x08072FE5u : 0x08072FDDu, IW);
      if (spawnY <= gStageCamera.y + 288)
        TIME(0x08072FDC, 0x08072FE2, spawnY >= gStageCamera.y - 128 ? 0x08073025u : 0x08072FE5u);
    }
  }
  if (IS_OUT_OF_DISPLAY_RANGE(spawnX, spawnY)) {
    TIME(0x08072FE4, 0x08072FF0, (u16)(s->x + 128) > 496 ? 0x08073009u : 0x08072FF3u, IW);
    if ((u16)(s->x + 128) <= 496) {
      TIME(0x08072FF2, 0x08072FFA, s->y + 128 < 0 ? 0x08073009u : 0x08072FFDu, IW);
      if (s->y + 128 >= 0) TIME(0x08072FFC, 0x08073006, s->y <= 288 ? 0x08073025u : 0x08073009u, IW);
    }
  }
#endif
  if (IS_OUT_OF_DISPLAY_RANGE(spawnX, spawnY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    TIME(0x08073008, 0x0807300C, 0x08001621u, IW);
    TaskDestroy(gCurTask);
    TIME(0x0807300E, 0x0807300E, 0x08073059u);
    TIME(0x08073058, 0x08073060, BACK);
    return;
  }

  TIME(0x08073024, 0x0807302C, block->shattered ? 0x0807302Fu : 0x08073035u, IW);
  if (block->shattered) {
    gCurTask->main = CODE(Task_DrisameIceBlockShatter);
    TIME(0x0807302E, 0x08073032, 0x08073035u, IW, IW);
  }

  TIME(0x08073034, 0x08073038, 0x080034CDu);
  UpdateSpriteAnimation(s);
  s->x = spawnX - gStageCamera.x;
  s->y = spawnY - gStageCamera.y;
  TIME(0x0807303A, 0x08073056, 0x08004159u, IW, IW, IW, IW);
  DisplaySprite(s);
  TIME(0x08073058, 0x08073060, BACK);
}

/** Task_DrisameIceBlockShatter, 0x0807306C: Drisame's block in pieces, each piece moving only two frames in
 *  every four, barriers drawn large and small in turn. Gone after thirty frames. */
void Task_DrisameIceBlockShatter(void) {
  struct DrisameIceBlock *block = TASK_DATA(gCurTask);
  struct Sprite *large = &block->large;
  struct Sprite *small = &block->small;
  s32 i;

  TIME(0x0807306C, 0x0807309A, (s8)(block->shatterTimer + 1) > SHATTER_FRAMES - 1 ? 0x0807309Du : 0x080730B1u, IW, IW, IW,
       IW);
  if ((s8)(++block->shatterTimer) > SHATTER_FRAMES - 1) {
    TIME(0x0807309C, 0x080730A0, 0x08001621u, IW);
    TaskDestroy(gCurTask);
    TIME(0x080730A2, 0x080730A2, 0x080731B7u);
    TIME(0x080731B6, 0x080731C4, BACK);
    return;
  }

  TIME(0x080730B0, 0x080730B4, 0x080034CDu);
  UpdateSpriteAnimation(large);
  TIME(0x080730B6, 0x080730BA, 0x080034CDu);
  UpdateSpriteAnimation(small);

  TIME(0x080730BC, 0x080730C4, (block->shatterTimer & 2) == 0 ? 0x080731B7u : 0x080730C7u, IW);
  if ((block->shatterTimer & 2) == 0) {
    TIME(0x080731B6, 0x080731C4, BACK);
    return;
  }

  TIME(0x080730C6, 0x080730E6, 0x080730E9u);
  for (i = 0; i < 4; i++) {
    TIME(0x080730E8, 0x080730EE, (i & 1) ? 0x080730F1u : 0x0807315Du);
    block->pieceQX[i] += block->pieceVX[i];
#ifndef MATCHING
    // the quarter pixels made whole pixels, rounded towards 0
    if (i & 1) {
      TIME(0x080730F0, 0x0807310C, block->pieceQX[i] >= 0 ? 0x08073111u : 0x0807310Fu, IW, IW, IW, IW);
      if (block->pieceQX[i] < 0) TIME(0x0807310E, 0x0807310E, 0x08073111u);
    } else {
      TIME(0x0807315C, 0x08073178, block->pieceQX[i] >= 0 ? 0x0807317Du : 0x0807317Bu, IW, IW, IW, IW);
      if (block->pieceQX[i] < 0) TIME(0x0807317A, 0x0807317A, 0x0807317Du);
    }
#endif
    block->pieceX[i] = block->pieceQX[i] / 4;
    block->pieceVY[i] += PIECE_GRAVITY;
    block->pieceY[i] += block->pieceVY[i] >> 8;
    if (i & 1) {
      large->x = block->pieceX[i] - gStageCamera.x;
      large->y = block->pieceY[i] - gStageCamera.y;
      TIME(0x08073110, 0x08073140, 0x08004159u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
      DisplaySprite(large);
      TIME(0x08073142, 0x08073142, 0x080731ADu);
    } else {
      small->x = block->pieceX[i] - gStageCamera.x;
      small->y = block->pieceY[i] - gStageCamera.y;
      TIME(0x0807317C, 0x080731AA, 0x08004159u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
      DisplaySprite(small);
    }
    TIME(0x080731AC, 0x080731B4, i < 3 ? 0x080730E9u : 0x080731B7u);
  }
  TIME(0x080731B6, 0x080731C4, BACK);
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
  struct Task *t;
  struct Drisame *drisame;
  struct Sprite *s;

  TIME(0x080727D8, 0x08072810, 0x08001589u);
  t = TaskCreate(CODE(Task_DrisameWait), sizeof(struct Drisame), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  drisame = TASK_DATA(t);
  s = &drisame->s;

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

  TIME(0x08072812, 0x08072868, 0x08006B55u, IW, IW, IW, IW, EW, IW, IW, IW, IW, IW, IW, EW, IW, EW, IW, EW);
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
  TIME(0x0807286A, 0x080728AA, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  TIME(0x080728AC, 0x080728B6, 0x08072C85u, IW, IW);
  drisame->blockTask = CreateIceBlock(s->x, s->y);
  TIME(0x080728B8, 0x080728CA, BACK, IW);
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

  TIME(0x080728E8, 0x0807294E, spawnX > gStageCamera.x + 368 ? 0x0807296Fu : 0x08072951u, IW, IW, IW, IW, IW, EW, IW, IW,
       IW, IW, IW, IW, IW, IW);
#ifndef MATCHING
  if (spawnX <= gStageCamera.x + 368) {
    TIME(0x08072950, 0x08072956, spawnX < gStageCamera.x - 128 ? 0x0807296Fu : 0x08072959u);
    if (spawnX >= gStageCamera.x - 128) {
      TIME(0x08072958, 0x08072964, spawnY > gStageCamera.y + 288 ? 0x0807296Fu : 0x08072967u, IW);
      if (spawnY <= gStageCamera.y + 288)
        TIME(0x08072966, 0x0807296C, spawnY >= gStageCamera.y - 128 ? 0x080729A9u : 0x0807296Fu);
    }
  }
  if (IS_OUT_OF_DISPLAY_RANGE(spawnX, spawnY)) {
    TIME(0x0807296E, 0x0807297C, (u16)(s->x + 128) > 496 ? 0x08072995u : 0x0807297Fu, IW);
    if ((u16)(s->x + 128) <= 496) {
      TIME(0x0807297E, 0x08072986, s->y + 128 < 0 ? 0x08072995u : 0x08072989u, IW);
      if (s->y + 128 >= 0) TIME(0x08072988, 0x08072992, s->y <= 288 ? 0x080729A9u : 0x08072995u, IW);
    }
  }
#endif
  if (IS_OUT_OF_DISPLAY_RANGE(spawnX, spawnY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, drisame->base.meX);
    TIME(0x08072994, 0x0807299C, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0807299E, 0x0807299E, 0x08072B61u);
    TIME(0x08072B60, 0x08072B6E, BACK);
    return;
  }

  dy = (gStagePlayer.y >> 8) - spawnY;
  dx = (gStagePlayer.x >> 8) - spawnX;
  TIME(0x080729A8, 0x080729D0, 0x0800338Du, IW, IW);
  angle = sa2__sub_8004418(dy, dx) & 0x3FF;
#ifndef MATCHING
  // the first test: the player on its left, and near
  TIME(0x080729D2, 0x080729E8, (u16)(angle - 385) > 254 ? 0x08072A93u : 0x080729EBu);
  if ((u16)(angle - 385) <= 254)
    TIME(0x080729EA, 0x08072A0A, dy * dy + dx * dx > DRISAME_NEAR ? 0x08072A93u : 0x08072A0Du, IW, (u32)dy, IW, (u32)dx);
#endif

  if ((u16)(angle - 385) <= 254
      && ((gStagePlayer.y >> 8) - spawnY) * ((gStagePlayer.y >> 8) - spawnY)
             + ((gStagePlayer.x >> 8) - spawnX) * ((gStagePlayer.x >> 8) - spawnX)
                 <= DRISAME_NEAR) {
    TIME(0x08072A0C, 0x08072A38, 0x080997E5u, IW, IW, IW, IW, IW, ROM);
    DIV_TIME(gSineTable[angle + 256], DRISAME_SPEED_DIV);
    ((struct DrisameIceBlock *)TASK_DATA(drisame->blockTask))->shattered = 1;
    s->frameFlags &= ~SPRITE_FLIP_X;
    if (Div(gSineTable[angle + 256], DRISAME_SPEED_DIV) < 0) {
      TIME(0x08072A3A, 0x08072A44, 0x080997E5u);
      DIV_TIME(gSineTable[angle + 256], DRISAME_SPEED_DIV);
      drisame->velX = Div(gSineTable[angle + 256], DRISAME_SPEED_DIV);
      TIME(0x08072A46, 0x08072A46, 0x08072A6Fu);
      TIME(0x08072A6E, 0x08072A80, 0x080997E5u, IW, ROM);
    } else {
      TIME(0x08072A3A, 0x08072A3C, 0x08072A65u);
      TIME(0x08072A64, 0x08072A6A, 0x080997E5u);
      DIV_TIME(gSineTable[angle + 256], DRISAME_SPEED_DIV);
      drisame->velX = -Div(gSineTable[angle + 256], DRISAME_SPEED_DIV);
      TIME(0x08072A6C, 0x08072A80, 0x080997E5u, IW, ROM);
    }
    DIV_TIME(gSineTable[angle], DRISAME_SPEED_DIV);
    drisame->velY = Div(gSineTable[angle], DRISAME_SPEED_DIV);
    drisame->qx = 0;
    drisame->qy = 0;
    gCurTask->main = CODE(Task_DrisameDart);
    TIME(0x08072A82, 0x08072A90, 0x08072A93u, IW, IW, IW, IW, IW);
  }
#ifndef MATCHING
  // the second test: the player on its right, and near
  TIME(0x08072A92, 0x08072AA2, (u16)(angle - 128) > 768 ? 0x08072AA5u : 0x08072B21u);
  if ((u16)(angle - 128) > 768)
    TIME(0x08072AA4, 0x08072ACA, dy * dy + dx * dx > DRISAME_NEAR ? 0x08072B21u : 0x08072ACDu, IW, (u32)dy, IW, (u32)dx);
#endif

  if ((u16)(angle - 128) > 768
      && ((gStagePlayer.y >> 8) - spawnY) * ((gStagePlayer.y >> 8) - spawnY)
             + ((gStagePlayer.x >> 8) - spawnX) * ((gStagePlayer.x >> 8) - spawnX)
                 <= DRISAME_NEAR) {
    TIME(0x08072ACC, 0x08072AFE, 0x080997E5u, IW, IW, IW, IW, IW, ROM);
    DIV_TIME(gSineTable[angle + 256], DRISAME_SPEED_DIV);
    ((struct DrisameIceBlock *)TASK_DATA(drisame->blockTask))->shattered = 1;
    s->frameFlags |= SPRITE_FLIP_X;
    drisame->velX = Div(gSineTable[angle + 256], DRISAME_SPEED_DIV);
    TIME(0x08072B00, 0x08072B10, 0x080997E5u, IW, ROM);
    DIV_TIME(gSineTable[angle], DRISAME_SPEED_DIV);
    drisame->velY = Div(gSineTable[angle], DRISAME_SPEED_DIV);
    drisame->qx = 0;
    drisame->qy = 0;
    gCurTask->main = CODE(Task_DrisameDart);
    TIME(0x08072B12, 0x08072B1E, 0x08072B21u, IW, IW, IW, IW, IW);
  }

  TIME(0x08072B20, 0x08072B2C, 0x0800B4F9u);
  if (Coll_Player_Enemy_Attack(s, spawnX, spawnY)) {
    TIME(0x08072B2E, 0x08072B38, 0x08001621u, IW);
    TaskDestroy(gCurTask);
    TIME(0x08072B3A, 0x08072B3A, 0x08072B61u);
    TIME(0x08072B60, 0x08072B6E, BACK);
    return;
  }

  TIME(0x08072B2E, 0x08072B30, 0x08072B55u);
  TIME(0x08072B54, 0x08072B58, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x08072B5A, 0x08072B5E, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08072B60, 0x08072B6E, BACK);
}

/** Task_DrisameDart, 0x08072B70: Drisame darting straight at where the player was, about 1.8 pixels a frame, and
 *  keeping going. It goes once its place and its sprite are both off the screen - the across it kept for its place
 *  while it waited tested for its across and its down, as the original does - and when the player beats it. */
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
  {
    // the original's test, the across it kept for its place tested for its across and its down
    s32 placeAt = drisame->spawnX;
    TIME(0x08072B70, 0x08072BE8, placeAt > gStageCamera.x + 368 ? 0x08072C09u : 0x08072BEBu, IW, IW, IW, IW, IW, IW, IW,
         IW, IW, IW, IW, EW, IW, IW, IW, IW, IW, IW, IW);
    if (placeAt <= gStageCamera.x + 368) {
      TIME(0x08072BEA, 0x08072BF0, placeAt < gStageCamera.x - 128 ? 0x08072C09u : 0x08072BF3u);
      if (placeAt >= gStageCamera.x - 128) {
        TIME(0x08072BF2, 0x08072BFE, placeAt > gStageCamera.y + 288 ? 0x08072C09u : 0x08072C01u, IW);
        if (placeAt <= gStageCamera.y + 288)
          TIME(0x08072C00, 0x08072C06, placeAt >= gStageCamera.y - 128 ? 0x08072C49u : 0x08072C09u);
      }
    }
    if (IS_OUT_OF_DISPLAY_RANGE(placeAt, placeAt)) {
      TIME(0x08072C08, 0x08072C14, (u16)(s->x + 128) > 496 ? 0x08072C2Du : 0x08072C17u, IW);
      if ((u16)(s->x + 128) <= 496) {
        TIME(0x08072C16, 0x08072C1E, s->y + 128 < 0 ? 0x08072C2Du : 0x08072C21u, IW);
        if (s->y + 128 >= 0) TIME(0x08072C20, 0x08072C2A, s->y <= 288 ? 0x08072C49u : 0x08072C2Du, IW);
      }
    }
  }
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
  if (IS_OUT_OF_DISPLAY_RANGE(drisame->spawnX, drisame->spawnX) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, drisame->base.meX);
    TIME(0x08072C2C, 0x08072C36, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x08072C38, 0x08072C38, 0x08072C79u);
    TIME(0x08072C78, 0x08072C80, BACK);
    return;
  }

  TIME(0x08072C48, 0x08072C56, 0x0800B4F9u);
  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TIME(0x08072C58, 0x08072C62, 0x08001621u, IW);
    TaskDestroy(gCurTask);
    TIME(0x08072C64, 0x08072C64, 0x08072C79u);
    TIME(0x08072C78, 0x08072C80, BACK);
    return;
  }

  TIME(0x08072C58, 0x08072C5A, 0x08072C6Du);
  TIME(0x08072C6C, 0x08072C70, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x08072C72, 0x08072C76, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08072C78, 0x08072C80, BACK);
}
