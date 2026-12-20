// Ice Mountain's block of ice: solid like a boulder until it breaks, when four shards spin out and fall.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "ice_block.h"

void VramFree(void *addr);
void sa2__sub_8004E14(struct Sprite *s, struct PieceTransform *transform);
u32 sub_800C394(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void CreateDustCloud(s16 x, s16 y);
void *CreateRoomEvent(void);
void TaskDestructor_EntityShared(struct Task *t);

extern u8 gOamMatrixIndex;   // the next of the console's matrices a turned sprite takes

// the block's sprite and the tiles it takes
#define ANIM_ICE_BLOCK 0x22B
#define TILES_ICE_BLOCK 25
// the sounds it breaks with: the first like a beaten enemy, then the block's own breaking
#define SE_ENEMY_DEFEAT 138
#define SE_ICE_BLOCK_BREAK 193
// a player standing on something, in the air, and dead; and a player curled up
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
#define CHARSTATE_SPINATTACK 5
// what a solid object answers for a player stood on it
#define SOLID_ON_TOP 0x8
// a block another console in the game has broken
#define MAP_ENTITY_SET_OFF_ELSEWHERE -3
// what this console tells the others when it breaks one
#define ROOMEVENT_PLATFORM_CHANGE 1
// the characters, by their numbers
#define CHARACTER_SONIC 0
#define CHARACTER_TAILS 1
#define CHARACTER_KNUCKLES 2
#define CHARACTER_AMY 3
// a box's sides from the point it's around
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
// whether two boxes touch: across, then down, each with either one first
#define BOXES_MEET_X(x0, b0, x1, b1)                                                   \
  ((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))  \
   || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))
#define BOXES_MEET_Y(y0, b0, y1, b1)                                               \
  ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))  \
   || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0)))
#define BOXES_MEET(x0, y0, b0, x1, y1, b1) (BOXES_MEET_X(x0, b0, x1, b1) && BOXES_MEET_Y(y0, b0, y1, b1))

// what this console tells the others of a block it broke: which region its entity is in, which entity, and
// what it does
struct RoomEventPlatform {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 x;
  /* 0x02 */ u8 y;
  /* 0x03 */ u8 id;
  /* 0x04 */ u8 action;
};

// the shards' two kinds, small and large, and the tiles each takes
#define ANIM_ICE_SHARDS_SMALL 0x22D
#define TILES_ICE_SHARDS_SMALL 4
#define ANIM_ICE_SHARDS_LARGE 0x22C
#define TILES_ICE_SHARDS_LARGE 64
// how many frames the shards fly, how fast they start up and fall back, how fast they grow and how big they get
#define PIECES_FRAMES 80
#define PIECES_RISE -0x200
#define PIECES_FALL 40
#define PIECES_GROWTH 1
#define PIECES_BIGGEST 0x200
// how far each pair of shards turns a frame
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

/** How a shard is turned, stretched and placed. The console's compiler made every struct a whole number of words
 *  long, so each takes 12 bytes in the shards' task. */
struct PieceTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  /* 0x0A */ u16 unused;
};

/** The task of an ice block's four shards: two small and two large, how each is turned, stretched and placed, the
 *  frames they have flown, and how fast they go up, in 256ths of a pixel. */
struct IceBlockShards {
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

/** The block's task: its entity and sprite. */
struct IceBlock {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
};

/** CreateEntity_IceBlock, 0x08091408: the task for an ice block entity, where it is in the stage, its sprite
 *  drawn eighth. */
void CreateEntity_IceBlock(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_IceBlock), sizeof(struct IceBlock), 0x2000, 0,
                              CODE(TaskDestructor_EntityShared));
  struct IceBlock *block = TASK_DATA(t);
  struct Sprite *s = &block->s;

  block->base.regionX = regionX;
  block->base.regionY = regionY;
  block->base.me = me;
  block->base.meX = me->x;
  block->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_ICE_BLOCK);
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_ICE_BLOCK;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** sub_8091E88, 0x08091B90: whether a player's attack box touches the block, in a state that breaks it: Amy
 *  with her hammer or her dive's slam, Tails flying or turning in flight as well as curled up or charging a
 *  spin dash, Knuckles gliding and its kin besides those, and Sonic curled up or charging. */
u32 sub_8091E88(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p) {
  if (p->character == CHARACTER_AMY) {
    if (((s8)p->unk40 == 87 || (s8)p->unk40 == 88 || (s8)p->unk40 == 89 || (s8)p->unk40 == 90
         || (s8)p->unk40 == 92)
        && p->bodySprite->s.hitboxes[1].index != -1
        && BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, p->bodySprite->s.hitboxes[1])) {
      return TRUE;
    }
  } else if (p->character == CHARACTER_TAILS) {
    if (((s8)p->unk40 == 53 || (s8)p->unk40 == 54 || (s8)p->unk40 == CHARSTATE_SPINATTACK
         || (s8)p->unk40 == 6 || (s8)p->unk40 == 7)
        && p->bodySprite->s.hitboxes[1].index != -1
        && BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, p->bodySprite->s.hitboxes[1])) {
      return TRUE;
    }
  } else if (p->character == CHARACTER_SONIC) {
    if (((s8)p->unk40 == CHARSTATE_SPINATTACK || (s8)p->unk40 == 6 || (s8)p->unk40 == 7)
        && p->bodySprite->s.hitboxes[1].index != -1
        && BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, p->bodySprite->s.hitboxes[1])) {
      return TRUE;
    }
  } else if (p->character == CHARACTER_KNUCKLES) {
    if (((s8)p->unk40 == 62 || (s8)p->unk40 == 63 || (s8)p->unk40 == 64 || (s8)p->unk40 == 65
         || (s8)p->unk40 == 66 || (s8)p->unk40 == 67 || (s8)p->unk40 == 68 || (s8)p->unk40 == 69
         || (s8)p->unk40 == CHARSTATE_SPINATTACK || (s8)p->unk40 == 6 || (s8)p->unk40 == 7)
        && p->bodySprite->s.hitboxes[1].index != -1
        && BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, p->bodySprite->s.hitboxes[1])) {
      return TRUE;
    }
  }

  return FALSE;
}

/** Task_IceBlock, 0x080914F8: the block in its place. Broken by a player -- coming down on it rolled up, which
 *  stands them on it first, or touching it with an attack -- or by another console in the game, it leaves a
 *  dust cloud and its shards, with its sounds, and drops whoever stood on it; this console tells the others
 *  when one of its players broke it. Otherwise it's solid to every player, and goes when its sprite is off the
 *  screen. It never comes back until the act starts over. */
void Task_IceBlock(void) {
  struct MapEntity *me;
  struct IceBlock *block;
  s32 i;
  struct Sprite *s;
  s16 worldX, worldY;
  bool32 landed;

  i = 0;
  block = TASK_DATA(gCurTask);
  s = &block->s;
  me = block->base.me;

  worldX = TO_WORLD_POS(block->base.meX, block->base.regionX);
  worldY = TO_WORLD_POS(me->y, block->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (gGameMode > 1 && (s8)me->x == MAP_ENTITY_SET_OFF_ELSEWHERE) {
    CreateDustCloud(worldX, worldY);
    m4aSongNumStart(SE_ENEMY_DEFEAT);

    // the place the shards turn about, as the screen's middle
    gUnknown_0300120C = s->x;
    gUnknown_030020C0 = s->y;
    CreateIceBlockShards(worldX - s->x, worldY - (s16)(s->y + 16));

    TaskDestroy(gCurTask);
    return;
  }

  do {
    struct StagePlayer *p = &PLAYER_AT(i);

    if (!(p->moveState & MOVESTATE_DEAD)) {
      if ((s8)p->unk40 == CHARSTATE_SPINATTACK) {
        u32 onTop;
        s32 ch;

        onTop = sub_80096B0(s, worldX, worldY, p);
        ch = p->character;
        landed = FALSE;

        if (ch != CHARACTER_AMY) {
          // worked out with the sign bit, as the original's code does
          landed = (-(onTop & SOLID_ON_TOP)) >> 31;
        }
      } else {
        landed = FALSE;
      }

      if (sub_800C394(s, worldX, worldY, p) || sub_8091E88(s, worldX, worldY, p) || landed) {
        s32 j = 0;

        do {
          struct StagePlayer *p = &PLAYER_AT(j);

          if ((p->moveState & MOVESTATE_STOOD_ON_OBJ) && p->unk28 == (u32)s) {
            p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
            p->moveState |= MOVESTATE_IN_AIR;
          }
        } while (++j < (s8)gUnknown_03005088);

        CreateDustCloud(worldX, worldY);
        m4aSongNumStart(SE_ENEMY_DEFEAT);

        gUnknown_0300120C = s->x;
        gUnknown_030020C0 = s->y;
        CreateIceBlockShards(worldX - s->x, worldY - (s16)(s->y + 16));

        if (gGameMode > 1) {
          struct RoomEventPlatform *roomEvent = CreateRoomEvent();
          roomEvent->type = ROOMEVENT_PLATFORM_CHANGE;
          roomEvent->x = block->base.regionX;
          roomEvent->y = block->base.regionY;
          roomEvent->id = block->base.id;
          roomEvent->action = 0;
        }

        m4aSongNumStart(SE_ICE_BLOCK_BREAK);
        TaskDestroy(gCurTask);
        return;
      }
    }

    sub_80096B0(s, worldX, worldY, p);
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, block->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else {
    DisplaySprite(s);
  }
}

/** CreateIceBlockShards, 0x08091780: an ice block's four shards at a place from the middle the screen turns
 *  about: a small one and a large one where the block was, and the same pair 16 pixels above. Each is turned by
 *  a matrix of its own, starting at its size and flying up. */
void CreateIceBlockShards(s16 x, s16 y) {
  struct Task *t = TaskCreate(CODE(Task_IceBlockShards), sizeof(struct IceBlockShards), 0x2000, 0,
                              CODE(TaskDestructor_IceBlockShards));
  struct IceBlockShards *shards = TASK_DATA(t);
  struct Sprite *s = &shards->s1;
  struct PieceTransform *tf = &shards->transform1;

  shards->frames = 0;
  shards->qSpeedY = PIECES_RISE;

  // a small shard
  s->graphics.dest = VramMalloc(TILES_ICE_SHARDS_SMALL);
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_ICE_SHARDS_SMALL;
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
  COPY_ON(s, &shards->s2);
  COPY_ON(tf, &shards->transform2);

  s->frameFlags = SPRITE_ROTATED(17);
  tf->y = y - 16;

  // a large shard, where the block was
  s = &shards->s3;
  COPY_ON(tf, &shards->transform3);

  s->graphics.dest = VramMalloc(TILES_ICE_SHARDS_LARGE);
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_ICE_SHARDS_LARGE;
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
  COPY_ON(s, &shards->s4);
  COPY_ON(tf, &shards->transform4);

  s->frameFlags = SPRITE_ROTATED(19);
  tf->y = y - 16;
}

/** A shard of the block for a frame, before it's shown: risen or fallen by the shards' speed, its place in the
 *  stage kept, and moved onto the screen and `dx` across. */
#define PIECE_ONTO_SCREEN(dx)    \
  tf->y += shards->qSpeedY >> 8; \
  stageX = tf->x;                \
  stageY = tf->y;                \
  tf->x -= gStageCamera.x;       \
  tf->y -= gStageCamera.y;       \
  tf->x += (dx);

/** The same shard at the shards' size, turned by `turn`, given the next of the console's matrices and shown, then
 *  put back at its place in the stage. */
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

/** Task_IceBlockShards, 0x08091948: an ice block's four shards flying apart: up, then falling faster each frame,
 *  the two of each size spreading to either side and turning opposite ways, and all growing a little. Then
 *  they're gone. */
void Task_IceBlockShards(void) {
  struct IceBlockShards *shards = TASK_DATA(gCurTask);
  struct Sprite *s = &shards->s1;
  struct PieceTransform *tf;
  u16 stageX, stageY;
  s16 scale;

  if (shards->frames++ > PIECES_FRAMES) {
    TaskDestroy(gCurTask);
    return;
  }

  shards->qSpeedY += PIECES_FALL;

  // the first small shard, which works out the shards' size from its own
  tf = &shards->transform1;
  PIECE_ONTO_SCREEN(-shards->frames * 2)
  scale = tf->scaleX + PIECES_GROWTH;
  if (scale > PIECES_BIGGEST) {
    scale = PIECES_BIGGEST;
  }
  PIECE_SHOWN(-PIECES_TURN_FAST)

  s = &shards->s2;
  tf = &shards->transform2;
  PIECE_ONTO_SCREEN(shards->frames)
  PIECE_SHOWN(PIECES_TURN_FAST)

  s = &shards->s3;
  tf = &shards->transform3;
  PIECE_ONTO_SCREEN(shards->frames * 2)
  PIECE_SHOWN(PIECES_TURN_SLOW)

  s = &shards->s4;
  tf = &shards->transform4;
  PIECE_ONTO_SCREEN(-shards->frames)
  PIECE_SHOWN(-PIECES_TURN_SLOW)
}

/** TaskDestructor_IceBlockShards, 0x08091F08: the shards gone, the tiles of the small and the large given back. */
void TaskDestructor_IceBlockShards(struct Task *t) {
  struct IceBlockShards *shards = TASK_DATA(t);

  VramFree(shards->s1.graphics.dest);
  VramFree(shards->s3.graphics.dest);
}
