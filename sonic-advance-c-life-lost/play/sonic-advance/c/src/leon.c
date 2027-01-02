// The Leon: a chameleon that walks its stretch of ground from end to end, turning round at each, and that stops to
// lash out with its tongue when the player is level with it and close in front. The fifth zone has it only when the
// game is set to Normal.
// Sources: SAT-R/sa1 at fdd8956, src/game/enemies/leon.c.
#include "core.h"
#include "save.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "leon.h"

extern struct PlayerSpriteInfo gUnknown_03005BE0;

u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
u32 Coll_DamagePlayer(struct StagePlayer *p);
void TaskDestructor_EntityShared(struct Task *t);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));

// its sprite and the tiles it takes
#define ANIM_LEON 430
#define TILES_LEON 24
// the zone that has it only on Normal
#define LEVEL_TO_ZONE(level) ((level) >> 1)
#define ZONE_5 4
#define DIFFICULTY_NORMAL 0
// the sprite drawn the other way round, as it faces right
#define SPRITE_FLIP_X 0x400
// its sprite's poses: walking, lashing out and turning
#define POSE_WALK 0
#define POSE_LASH 1
#define POSE_TURN 2
// its speed walking, in 256ths of a pixel a frame
#define LEON_SPEED 0xA0
// how far below its place the ground is looked for, in pixels, and how far each look reaches
#define LEON_FEET 3
#define LEON_GROUND_STEP 8
// a tile's width in pixels
#define TILE_WIDTH 8
// how near the player has to be in front of it, in pixels, and how far above and below it
#define LEON_SEES 80
#define LEON_SEES_ABOVE 32
#define LEON_SEES_BELOW 8
// the frames it waits after lashing out before it can again
#define LEON_REST_FRAMES 60
// the frames of a turn
#define TURN_FRAMES 14
// a hitbox that isn't there
#define HITBOX_INACTIVE -1
// a player's state: dead
#define MOVESTATE_DEAD 0x80
// the frames of a lash
#define LASH_FRAMES 31
// a box's sides from where its sprite is
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
// whether two boxes touch: across, then down, each with either one first
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

/** The Leon's task: its entity and sprite, room for a second hitbox, how far it has walked, in 256ths of a pixel, its
 *  speed, the frames of its turn or lash, how far the ground has moved it up or down, and the frames left of its
 *  rest. */
struct Leon {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Hitbox tongue;
  /* 0x44 */ s32 walked;
  /* 0x48 */ s16 speed;
  /* 0x4A */ s16 frames;
  /* 0x4C */ s16 groundY;
  /* 0x4E */ s16 rest;
};

void Task_LeonLash(void);

/** CreateEntity_Leon, 0x0806E698: the Leon's task for its entity and its sprite where it is in the stage, walking
 *  left. The fifth zone has none unless the game is set to Normal. */
void CreateEntity_Leon(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  if ((LEVEL_TO_ZONE(gCurrentLevel) != ZONE_5) || (gLoadedSaveGame.difficultyLevel == DIFFICULTY_NORMAL)) {
    struct Task *t = TaskCreate(CODE(Task_LeonInit), sizeof(struct Leon), 0x2000, 0, CODE(TaskDestructor_EntityShared));
    struct Leon *leon = TASK_DATA(t);
    struct Sprite *s = &leon->s;

    leon->base.regionX = regionX;
    leon->base.regionY = regionY;
    leon->base.me = me;
    leon->base.meX = me->x;
    leon->base.id = id;

    leon->speed = -LEON_SPEED;
    leon->walked = 0;
    leon->groundY = 0;
    leon->frames = 0;

    s->x = TO_WORLD_POS(me->x, regionX);
    s->y = TO_WORLD_POS(me->y, regionY);

    SET_MAP_ENTITY_INITIALIZED(me);

    s->graphics.dest = VramMalloc(TILES_LEON);
    s->oamFlags = SPRITE_OAM_ORDER(18);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_LEON;
    s->variant = POSE_WALK;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = HITBOX_INACTIVE;
    s->frameFlags = SPRITE_PRIORITY(2);

    UpdateSpriteAnimation(s);
  }
}

/** Task_LeonInit, 0x0806E7C0: the Leon walking, kept on the ground, turning at either end of its stretch, and
 *  stopping to lash out when it has rested and the player is level with it and close in front. Off the screen it
 *  goes, and so it does when the player beats it. */
void Task_LeonInit(void) {
  struct Leon *leon = TASK_DATA(gCurTask);
  struct Sprite *s = &leon->s;
  struct MapEntity *me = leon->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;
  u8 rotation;

  worldX = TO_WORLD_POS(leon->base.meX, leon->base.regionX);
  worldY = TO_WORLD_POS(me->y, leon->base.regionY);

  fromX = worldX;
  fromY = worldY;

  leon->walked += leon->speed;

  worldX += leon->walked >> 8;
  worldY += leon->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, leon->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  leon->groundY += EntitySensorCast(worldY + LEON_FEET, worldX, 1, LEON_GROUND_STEP, &rotation, CODE(GetTileHeightAndRotation));

  if ((leon->walked >> 8) <= (s8)me->d[0] * TILE_WIDTH) {
    if (~s->frameFlags & SPRITE_FLIP_X) {
      leon->speed = +LEON_SPEED;
      leon->frames = 0;
      s->variant = POSE_TURN;
      gCurTask->main = CODE(Task_LeonTurn);
      s->frameFlags |= SPRITE_FLIP_X;
    }
  } else if ((leon->walked >> 8) >= ((s8)me->d[0] + me->d[2]) * TILE_WIDTH) {
    if (s->frameFlags & SPRITE_FLIP_X) {
      leon->speed = -LEON_SPEED;
      leon->frames = 0;
      s->variant = POSE_TURN;
      s->frameFlags &= ~SPRITE_FLIP_X;
      gCurTask->main = CODE(Task_LeonTurn);
    }
  } else {
    if (leon->rest == 0) {
      if (((gStagePlayer.y >> 8) <= worldY + LEON_SEES_BELOW) && (worldY - LEON_SEES_ABOVE <= (gStagePlayer.y >> 8))) {
        if (s->frameFlags & SPRITE_FLIP_X) {
          if ((gStagePlayer.x >> 8) >= worldX && (worldX + LEON_SEES >= (gStagePlayer.x >> 8))) {
            leon->rest = LEON_REST_FRAMES;
            leon->frames = 0;
            s->variant = POSE_LASH;
            gCurTask->main = CODE(Task_LeonLash);
          }
        } else {
          if (((gStagePlayer.x >> 8) <= worldX) && (worldX - LEON_SEES <= (gStagePlayer.x >> 8))) {
            leon->rest = LEON_REST_FRAMES;
            leon->frames = 0;
            s->variant = POSE_LASH;
            gCurTask->main = CODE(Task_LeonLash);
          }
        }
      }
    } else {
      leon->rest--;
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_LeonTurn, 0x0806EA44: the Leon turning round on the spot at an end of its stretch, kept on the ground, then
 *  walking back the other way. Off the screen it goes, and so it does when the player beats it. */
void Task_LeonTurn(void) {
  struct Leon *leon = TASK_DATA(gCurTask);
  struct Sprite *s = &leon->s;
  struct MapEntity *me = leon->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;
  u8 rotation;

  worldX = TO_WORLD_POS(leon->base.meX, leon->base.regionX);
  worldY = TO_WORLD_POS(me->y, leon->base.regionY);

  fromX = worldX;
  fromY = worldY;

  worldX = fromX + (leon->walked >> 8);
  worldY = fromY + leon->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, leon->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  leon->groundY += EntitySensorCast(worldY + LEON_FEET, worldX, 1, LEON_GROUND_STEP, &rotation, CODE(GetTileHeightAndRotation));

  if (++leon->frames == TURN_FRAMES) {
    s->variant = POSE_WALK;
    gCurTask->main = CODE(Task_LeonInit);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_LeonLash, 0x0806EBAC: the Leon lashing out with its tongue, kept on the ground, hurting the player while the
 *  tongue's hitbox is out, then walking again. Off the screen it goes, and so it does when the player beats it. */
void Task_LeonLash(void) {
  struct Leon *leon = TASK_DATA(gCurTask);
  struct Sprite *s = &leon->s;
  struct MapEntity *me = leon->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;
  u8 rotation;

  worldX = TO_WORLD_POS(leon->base.meX, leon->base.regionX);
  worldY = TO_WORLD_POS(me->y, leon->base.regionY);

  fromX = worldX;
  fromY = worldY;

  worldX = fromX + (leon->walked >> 8);
  worldY = fromY + leon->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, leon->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (leon->tongue.index != HITBOX_INACTIVE) {
    if (BOXES_TOUCH(worldX, worldY, leon->tongue, gStagePlayer.x >> 8, gStagePlayer.y >> 8,
                    gUnknown_03005BE0.s.hitboxes[0])) {
      Coll_DamagePlayer(&gStagePlayer);
    }
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  leon->groundY += EntitySensorCast(worldY + LEON_FEET, worldX, 1, LEON_GROUND_STEP, &rotation, CODE(GetTileHeightAndRotation));

  if (++leon->frames == LASH_FRAMES) {
    s->variant = POSE_WALK;
#ifndef MATCHING
    // with the bugs fixed the tongue's box goes with the tongue, where the cartridge keeps it for the next lash's
    // first frames (enemies.js)
    extern int sa_fixes_on(void);
    if (sa_fixes_on()) leon->tongue.index = HITBOX_INACTIVE;
#endif
    gCurTask->main = CODE(Task_LeonInit);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}
