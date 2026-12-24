// The rock: a boulder in the way, solid to stand on and push against, that a player breaks by coming down on it
// spinning or with an attack, or Amy with her hammer. It flies apart in four pieces that spin and grow as they fall.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"

u32 sub_800C394(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_AmyHammer_Spring(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void CreateDustCloud(s16 x, s16 y);
void *CreateRoomEvent(void);
void TaskDestructor_EntityShared(struct Task *t);
void VramFree(void *addr);

extern u8 gOamMatrixIndex;   // the next of the console's matrices a turned sprite takes

// its sprite and the tiles it takes
#define ANIM_ROCK 458
#define TILES_ROCK 24
// its two kinds of piece, small and large, and the tiles each takes
#define ANIM_ROCK_PIECE_SMALL 459
#define TILES_ROCK_PIECE_SMALL 1
#define ANIM_ROCK_PIECE_LARGE 460
#define TILES_ROCK_PIECE_LARGE 4
// the sound it breaks with, an item box's too
#define SE_ROCK_BREAKS 138
// a player standing on something, and in the air
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8
// a rock another console in the game has broken
#define MAP_ENTITY_SET_OFF_ELSEWHERE -3
// what this console tells the others when it breaks one
#define ROOMEVENT_PLATFORM_CHANGE 1
// Amy, who breaks it with her hammer
#define CHARACTER_AMY 3
// how many frames the pieces fly, how fast they start up and fall back, how fast they grow and how big they get
#define PIECES_FRAMES 60
#define PIECES_RISE -0x200
#define PIECES_FALL 40
#define PIECES_GROWTH 8
#define PIECES_BIGGEST 0x200
// how far each pair of pieces turns a frame
#define PIECES_TURN_FAST 42
#define PIECES_TURN_SLOW 14
// a sprite turned, at twice its size, by one of the console's matrices
#define SPRITE_ROTATED(matrix) ((matrix) | 0x20 | 0x40)
// what `from` points at copied to `to`, and `from` pointed at the copy: the original names the copy's place in the
// copy itself, which the console's compiler takes after where from; elsewhere that order has to be written out
#ifdef MATCHING
#define COPY_ON(from, to) DMA3_COPY16(from, (from = (to)), sizeof(*(from)))
#else
#define COPY_ON(from, to) { DMA3_COPY16(from, to, sizeof(*(from))) from = (to); }
#endif

/** How a piece is turned, stretched and placed. The console's compiler made every struct a whole number of words
 *  long, so each takes 12 bytes in the pieces' task. */
struct PieceTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  /* 0x0A */ u16 unused;
};

void sa2__sub_8004E14(struct Sprite *s, struct PieceTransform *transform);

/** What a console tells the others of a rock it broke: which region its entity is in, which entity, and what it
 *  does. */
struct RoomEventPlatform {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 x;
  /* 0x02 */ u8 y;
  /* 0x03 */ u8 id;
  /* 0x04 */ u8 action;
};

/** The rock's task: its entity and sprite. */
struct Decoration {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
};

/** The task of the rock's four pieces: two small and two large, how each is turned, stretched and placed, the frames
 *  they have flown, and how fast they go up, in 256ths of a pixel. */
struct DecorationDebris {
  /* 0x00 */ struct Sprite s1;
  /* 0x30 */ struct Sprite s2;
  /* 0x60 */ struct Sprite s3;
  /* 0x90 */ struct Sprite s4;
  /* 0xC0 */ struct PieceTransform transform1;
  /* 0xCC */ struct PieceTransform transform2;
  /* 0xD8 */ struct PieceTransform transform3;
  /* 0xE4 */ struct PieceTransform transform4;
  /* 0xF0 */ u16 frames;
  /* 0xF2 */ s16 qSpeedY;
};

void Task_DecorationMain(void);
void CreateDecorationDebris(s16 x, s16 y);
void Task_DecorationDebrisMain(void);
void TaskDestructor_DecorationDebris(struct Task *t);

/** CreateEntity_Decoration, 0x08023150: the rock's task for its entity, and its sprite where it is in the stage. */
void CreateEntity_Decoration(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_DecorationMain), sizeof(struct Decoration), 0x2000, 0,
                              CODE(TaskDestructor_EntityShared));
  struct Decoration *rock = TASK_DATA(t);
  struct Sprite *s = &rock->s;

  rock->base.regionX = regionX;
  rock->base.regionY = regionY;
  rock->base.me = me;
  rock->base.meX = me->x;
  rock->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_ROCK);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_ROCK;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_DecorationMain, 0x0802323C: the rock in its place. Broken by a player, or by another console in the game, it
 *  leaves a dust cloud and its pieces, with the sound of breaking, and drops whoever stood on it; this console tells
 *  the others when one of its players broke it. Otherwise it's solid to the player and the partner, and goes when its
 *  sprite is off the screen. */
void Task_DecorationMain(void) {
  struct Decoration *rock = TASK_DATA(gCurTask);
  struct Sprite *s = &rock->s;
  struct MapEntity *me = rock->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(rock->base.meX, rock->base.regionX);
  worldY = TO_WORLD_POS(me->y, rock->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (gGameMode > 1 && (s8)me->x == MAP_ENTITY_SET_OFF_ELSEWHERE) {
    CreateDustCloud(worldX, worldY);
    m4aSongNumStart(SE_ROCK_BREAKS);

    // the place the pieces turn about, as the screen's middle
    gUnknown_0300120C = s->x;
    gUnknown_030020C0 = s->y;
    CreateDecorationDebris(worldX - s->x, worldY - s->y - 16);

    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      gStagePlayer.moveState |= MOVESTATE_IN_AIR;
    }

    TaskDestroy(gCurTask);
    return;
  } else if (sub_800C394(s, worldX, worldY, &gStagePlayer)
             || (gStagePlayer.character == CHARACTER_AMY && Coll_AmyHammer_Spring(s, worldX, worldY, &gStagePlayer))
             || ((s8)gUnknown_03005088 == 2 && sub_800C394(s, worldX, worldY, &gStagePartner))) {
#ifndef MATCHING
    sa_rush_broke(&gStagePlayer);
#endif
    CreateDustCloud(worldX, worldY);

    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      gStagePlayer.moveState |= MOVESTATE_IN_AIR;
    }

    if ((s8)gUnknown_03005088 == 2) {
      if ((gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePartner.unk28 == (u32)s) {
        gStagePartner.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        gStagePartner.moveState |= MOVESTATE_IN_AIR;
      }
    }

    m4aSongNumStart(SE_ROCK_BREAKS);

    gUnknown_0300120C = s->x;
    gUnknown_030020C0 = s->y;
    CreateDecorationDebris(worldX - s->x, worldY - s->y - 16);

    if (gGameMode > 1) {
      struct RoomEventPlatform *roomEvent = CreateRoomEvent();
      roomEvent->type = ROOMEVENT_PLATFORM_CHANGE;
      roomEvent->x = rock->base.regionX;
      roomEvent->y = rock->base.regionY;
      roomEvent->id = rock->base.id;
      roomEvent->action = 0;
    }

    TaskDestroy(gCurTask);
    return;
  } else {
    sub_80096B0(s, worldX, worldY, &gStagePlayer);

    if ((s8)gUnknown_03005088 == 2) {
      sub_80096B0(s, worldX, worldY, &gStagePartner);
    }

    if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, rock->base.meX);
      TaskDestroy(gCurTask);
      return;
    } else {
      DisplaySprite(s);
    }
  }
}

/** CreateDecorationDebris, 0x080234A0: the rock's four pieces at a place from the middle the screen turns about: a
 *  small one and a large one where the rock was, and the same pair 16 pixels above. Each is turned by a matrix of its
 *  own, starting at its size and flying up. */
void CreateDecorationDebris(s16 x, s16 y) {
  struct Task *t = TaskCreate(CODE(Task_DecorationDebrisMain), sizeof(struct DecorationDebris), 0x2000, 0,
                              CODE(TaskDestructor_DecorationDebris));
  struct DecorationDebris *debris = TASK_DATA(t);
  struct Sprite *s = &debris->s1;
  struct PieceTransform *tf = &debris->transform1;

  debris->frames = 0;
  debris->qSpeedY = PIECES_RISE;

  // a small piece
  s->graphics.dest = VramMalloc(TILES_ROCK_PIECE_SMALL);
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_ROCK_PIECE_SMALL;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_ROTATED(16);

  tf->rotation = 0;
  tf->scaleX = 0x100;
  tf->scaleY = 0x100;
  tf->x = x;
  tf->y = y;
  UpdateSpriteAnimation(s);

  // the same, above it
  COPY_ON(s, &debris->s2);
  COPY_ON(tf, &debris->transform2);

  s->frameFlags = SPRITE_ROTATED(17);
  tf->y = y - 16;

  // a large piece, where the rock was
  s = &debris->s3;
  COPY_ON(tf, &debris->transform3);

  s->graphics.dest = VramMalloc(TILES_ROCK_PIECE_LARGE);
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_ROCK_PIECE_LARGE;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_ROTATED(18);

  tf->y = y;
  UpdateSpriteAnimation(s);

  // the same, above it
  COPY_ON(s, &debris->s4);
  COPY_ON(tf, &debris->transform4);

  s->frameFlags = SPRITE_ROTATED(19);
  tf->y = y - 16;
}

/** A piece of the rock for a frame, before it's shown: risen or fallen by the pieces' speed, its place in the stage
 *  kept, and moved onto the screen and `dx` across. */
#define PIECE_ONTO_SCREEN(dx)    \
  tf->y += debris->qSpeedY >> 8; \
  stageX = tf->x;                \
  stageY = tf->y;                \
  tf->x -= gStageCamera.x;       \
  tf->y -= gStageCamera.y;       \
  tf->x += (dx);

/** The same piece at the pieces' size, turned by `turn`, given the next of the console's matrices and shown, then put
 *  back at its place in the stage. */
#define PIECE_SHOWN(turn)             \
  tf->scaleX = scale;                 \
  tf->scaleY = scale;                 \
  tf->rotation += (turn);             \
  s->frameFlags &= ~0x1F;             \
  s->frameFlags |= gOamMatrixIndex++; \
  sa2__sub_8004E14(s, tf);            \
  DisplaySprite(s);                   \
  tf->x = stageX;                     \
  tf->y = stageY;

/** Task_DecorationDebrisMain, 0x08023668: the rock's four pieces flying apart for a second: up, then falling faster
 *  each frame, the two of each size spreading to either side and turning opposite ways, and all growing to twice
 *  their size. Then they're gone. */
void Task_DecorationDebrisMain(void) {
  struct DecorationDebris *debris = TASK_DATA(gCurTask);
  struct Sprite *s = &debris->s1;
  struct PieceTransform *tf;
  u16 stageX, stageY;
  s16 scale;

  if (debris->frames++ > PIECES_FRAMES) {
    TaskDestroy(gCurTask);
    return;
  }

  debris->qSpeedY += PIECES_FALL;

  // the first small piece, which works out the pieces' size from its own
  tf = &debris->transform1;
  PIECE_ONTO_SCREEN(-debris->frames * 2)
  scale = tf->scaleX + PIECES_GROWTH;
  if (scale > PIECES_BIGGEST) {
    scale = PIECES_BIGGEST;
  }
  PIECE_SHOWN(-PIECES_TURN_FAST)

  s = &debris->s2;
  tf = &debris->transform2;
  PIECE_ONTO_SCREEN(debris->frames)
  PIECE_SHOWN(PIECES_TURN_FAST)

  s = &debris->s3;
  tf = &debris->transform3;
  PIECE_ONTO_SCREEN(debris->frames * 2)
  PIECE_SHOWN(PIECES_TURN_SLOW)

  s = &debris->s4;
  tf = &debris->transform4;
  PIECE_ONTO_SCREEN(-debris->frames)
  PIECE_SHOWN(-PIECES_TURN_SLOW)
}

/** TaskDestructor_DecorationDebris, 0x080238B0: the pieces gone, the tiles of the small and the large given back. */
void TaskDestructor_DecorationDebris(struct Task *t) {
  struct DecorationDebris *debris = TASK_DATA(t);

  VramFree(debris->s1.graphics.dest);
  VramFree(debris->s3.graphics.dest);
}
