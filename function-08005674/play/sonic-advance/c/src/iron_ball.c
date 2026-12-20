// The iron ball: a spiked ball that swings to and fro across its stretch of the stage, side to side or up and down,
// and hurts a player it touches.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/iron_ball.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "iron_ball.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_DamagePlayer(struct StagePlayer *p);

extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
// the steps in a full turn of the sine, less one
#define ONE_CYCLE 1023

// the frames the stage has run
#define gStageTime gUnknown_03005120
// how many characters play, one or two
#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)

// the ball's sprite, the one the fifth zone has instead, and the tiles each takes
#define ANIM_IRON_BALL 510
#define ANIM_IRON_BALL_ZONE_5 541
#define TILES_IRON_BALL 36
// the zone with its own ball
#define LEVEL_TO_ZONE(level) ((level) >> 1)
#define ZONE_5 4
// how fast it swings: the steps through the sine each frame takes
#define SWING_SPEED 4
// where in its swing a ball starts when it starts from the other side: half way round the 256 frames of a swing
#define SWING_HALF_WAY 0x80
// the frames of a whole swing, less one
#define SWING_FRAMES_MASK 0xFF
// a tile's width in 256ths of a pixel, and the sine's 16384 taken down to one
#define TILE_WIDTH_Q 0x800
#define SINE_SHIFT 14
// a player who is dead
#define MOVESTATE_DEAD 0x80
// a hitbox that isn't there
#define HITBOX_INACTIVE -1

/** The iron ball's task: its entity and its sprite, where in its swing it started, how far it has swung across and
 *  down, in 256ths of a pixel, how fast it swings across and down, and a number nothing reads. */
struct IronBall {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u16 phase;
  /* 0x40 */ s32 offsetX;
  /* 0x44 */ s32 offsetY;
  /* 0x48 */ s16 speedX;
  /* 0x4A */ s16 speedY;
  /* 0x4C */ s16 unused;
};

/** CreateEntity_IronBall, 0x0808B998: the iron ball's task for its entity and its sprite where it is in the stage.
 *  It swings side to side when its entity is wider than tall, up and down otherwise, and starts half way round when
 *  its entity's number that way is below zero. */
void CreateEntity_IronBall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_IronBallMain), sizeof(struct IronBall), 0x2000, 0, CODE(TaskDestructor_IronBall));
  struct IronBall *ball = TASK_DATA(t);
  struct Sprite *s = &ball->s;

  ball->base.regionX = regionX;
  ball->base.regionY = regionY;
  ball->base.me = me;
  ball->base.meX = me->x;
  ball->base.id = id;
  ball->offsetX = 0;
  ball->offsetY = 0;
  ball->unused = 0;

  if (me->d[2] > me->d[3]) {
    if ((s8)me->d[0] >= 0) {
      ball->speedX = SWING_SPEED;
      ball->phase = 0;
      ball->speedY = 0;
    } else {
      ball->speedX = SWING_SPEED;
      ball->phase = SWING_HALF_WAY;
      ball->speedY = 0;
    }
  } else {
    if ((s8)me->d[1] >= 0) {
      ball->speedX = 0;
      ball->speedY = SWING_SPEED;
      ball->phase = 0;
    } else {
      ball->speedX = 0;
      ball->speedY = SWING_SPEED;
      ball->phase = SWING_HALF_WAY;
    }
  }

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  if (LEVEL_TO_ZONE(gCurrentLevel) == ZONE_5) {
    s->graphics.dest = VramMalloc(TILES_IRON_BALL);
    s->graphics.anim = ANIM_IRON_BALL_ZONE_5;
    s->variant = 0;
  } else {
    s->graphics.dest = VramMalloc(TILES_IRON_BALL);
    s->graphics.anim = ANIM_IRON_BALL;
    s->variant = 0;
  }

  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_IronBallMain, 0x0808BB10: the iron ball swung along a sine as far as its entity is wide or tall, hurting a
 *  living player it touches, drawn where it is on the screen, and gone once its place and its sprite are both too far
 *  off the screen. */
void Task_IronBallMain(void) {
  struct IronBall *ball = TASK_DATA(gCurTask);
  struct Sprite *s = &ball->s;
  s16 worldX, worldY;
  struct MapEntity *me = ball->base.me;
  s32 i;

  if (ball->speedX != 0) {
    s32 reach = me->d[2] * TILE_WIDTH_Q;
    ball->offsetX = (reach * SIN((ball->speedX * ((gStageTime + ball->phase) & SWING_FRAMES_MASK)) & ONE_CYCLE)) >> SINE_SHIFT;
  }

  if (ball->speedY != 0) {
    s32 reach = me->d[3] * TILE_WIDTH_Q;
    ball->offsetY = (reach * SIN((ball->speedY * ((gStageTime + ball->phase) & SWING_FRAMES_MASK)) & ONE_CYCLE)) >> SINE_SHIFT;
  }

  worldX = TO_WORLD_POS(ball->base.meX, ball->base.regionX);
  worldY = TO_WORLD_POS(me->y, ball->base.regionY);

  s->x = (worldX - gStageCamera.x) + (ball->offsetX >> 8);
  s->y = (worldY - gStageCamera.y) + (ball->offsetY >> 8);

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (Coll_Player_Entity_Intersection(s, worldX + (ball->offsetX >> 8), worldY + (ball->offsetY >> 8), &PLAYER_AT(i))) {
        Coll_DamagePlayer(&PLAYER_AT(i));
      }
    }
  } while (++i < gNumSingleplayerCharacters);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, ball->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else {
    DisplaySprite(s);
  }
}

/** TaskDestructor_IronBall, 0x0808BD2C: the iron ball's tiles given back. */
void TaskDestructor_IronBall(struct Task *t) {
  struct IronBall *ball = TASK_DATA(t);
  VramFree(ball->s.graphics.dest);
}
