// The Wamu: a sea snake that swims its stretch of water from end to end in a wave, its head followed by four parts of
// its body and tail along the way the head came. The head can be beaten; the body and tail only hurt.
// Sources: SAT-R/sa1 at fdd8956, src/game/enemies/wamu.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "wamu.h"

int Div(int num, int denom);
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
u32 Coll_DamagePlayer(struct StagePlayer *p);

extern struct PlayerSpriteInfo gUnknown_03005BE0;   // the player's body sprite

extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])
// the angles of a full turn, less one
#define ONE_CYCLE 1023

// its sprite, the tiles each part takes, and where it comes among the sprites drawn
#define ANIM_WAMU 431
#define TILES_WAMU 4
#define WAMU_OAM_ORDER 18
// the sprite's poses: its head, its body and its tail
#define POSE_HEAD 0
#define POSE_BODY 1
#define POSE_TAIL 2
// a hitbox that isn't there
#define HITBOX_INACTIVE -1
// the sprite drawn the other way round, as it faces right
#define SPRITE_FLIP_X 0x400
// its speed, in 256ths of a pixel a frame, which nothing reads
#define WAMU_SPEED 0xA0
// the places its head has been that it keeps, one a frame
#define WAMU_PLACES 64
// what keeps a count of places back within those kept
#define WAMU_PLACE_MASK (WAMU_PLACES - 1)
// the angle it starts at, and the angles its wave turns between: facing right it goes on round past the top of the
// turn, from one of these to the other
#define WAMU_ANGLE_START 100
#define WAMU_ANGLE_RIGHT_LOW 100
#define WAMU_ANGLE_RIGHT_HIGH 924
// how many angles lie strictly between those two, the ones it must not be at
#define WAMU_ANGLES_BETWEEN 823
// facing left it swings between these two
#define WAMU_ANGLE_LEFT_LOW 412
#define WAMU_ANGLE_LEFT_HIGH 612
// how far the angle moves each frame, and how far going back down when it faces left
#define WAMU_ANGLE_STEP 5
#define WAMU_ANGLE_STEP_BACK 8
// what the angle flips by when it turns round: half of half a turn
#define WAMU_ANGLE_TURN 0x100
// what the wave's cosine and sine are divided by for each frame's move, across and down, and how much less across for
// each one of its entity's fourth number
#define WAMU_EASE 80
#define WAMU_EASE_LESS 4
// how many frames behind the head each part is drawn, across and down: the tail and the part before it, then the two
// parts of the body
#define TAIL_BEHIND_X 24
#define TAIL_BEHIND_Y 40
#define TAIL_NEAR_BEHIND_X 19
#define TAIL_NEAR_BEHIND_Y 30
#define BODY_BEHIND_X 14
#define BODY_BEHIND_Y 20
#define BODY_NEAR_BEHIND_X 7
#define BODY_NEAR_BEHIND_Y 10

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

/** The Wamu's task: its entity, the sprites of its head, its body and its tail, each with room after it that nothing
 *  uses, how far it has swum from its place, across and down, in 256ths of a pixel, the angle of its wave, its speed,
 *  the last places its head has been in the stage, whether the angle is going up, and which place was kept last. */
struct Wamu {
  /* 0x000 */ struct SpriteBase base;
  /* 0x00C */ struct Sprite head;
  /* 0x03C */ u8 filler3C[0xC];
  /* 0x048 */ struct Sprite body;
  /* 0x078 */ u8 filler78[0xC];
  /* 0x084 */ struct Sprite tail;
  /* 0x0B4 */ s32 qSwumX;
  /* 0x0B8 */ s32 qSwumY;
  /* 0x0BC */ s16 angle;
  /* 0x0BE */ s16 qSpeed;
  /* 0x0C0 */ s16 worldXs[WAMU_PLACES];
  /* 0x140 */ s16 worldYs[WAMU_PLACES];
  /* 0x1C0 */ u8 angleRising;
  /* 0x1C1 */ u8 place;
};

/** CreateEntity_Wamu, 0x0806EDE8: the Wamu's task for its entity, swimming left, every place it keeps set to where
 *  it starts, and the sprites of its head, body and tail. The body and tail are placed after the entity is marked
 *  taken, so they start where that mark puts them, until the first frame moves them. */
void CreateEntity_Wamu(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Wamu), sizeof(struct Wamu), 0x2000, 0, CODE(TaskDestructor_Wamu));
  struct Wamu *wamu = TASK_DATA(t);
  struct Sprite *s = &wamu->head;
  u8 i;

  wamu->base.regionX = regionX;
  wamu->base.regionY = regionY;
  wamu->base.me = me;
  wamu->base.meX = me->x;
  wamu->base.id = id;

  wamu->qSpeed = -WAMU_SPEED;
  wamu->qSwumX = 0;
  wamu->qSwumY = 0;
  wamu->angle = WAMU_ANGLE_START;
  wamu->angleRising = TRUE;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  for (i = 0; i < WAMU_PLACES; i++) {
    wamu->worldXs[i] = s->x;
    wamu->worldYs[i] = s->y;
  }

  wamu->place = 0;

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_WAMU);
  s->oamFlags = SPRITE_OAM_ORDER(WAMU_OAM_ORDER);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_WAMU;
  s->variant = POSE_HEAD;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);

  s = &wamu->body;
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_WAMU);
  s->oamFlags = SPRITE_OAM_ORDER(WAMU_OAM_ORDER);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_WAMU;
  s->variant = POSE_BODY;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);

  s = &wamu->tail;
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_WAMU);
  s->oamFlags = SPRITE_OAM_ORDER(WAMU_OAM_ORDER);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_WAMU;
  s->variant = POSE_TAIL;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_Wamu, 0x0806EFF8: the Wamu swimming. Its head moves along its wave, the angle swinging between its two ends,
 *  and turns round at either end of its stretch when the wave is at an end too. The head's place is kept each frame,
 *  and the tail and the body are each drawn twice where the head was some frames before, pulled half way towards
 *  the head across; any of the four that touches the player hurts them. Off the screen it goes, and so it does when
 *  the player beats its head. */
void Task_Wamu(void) {
  struct MapEntity *me;
  struct Wamu *wamu;
  s16 worldX, worldY;
  // half the gap from a part to the head, which the original works out once and leaves, then works out again
  s16 half;
  struct Sprite *s;
  struct Sprite *body;
  struct Sprite *tail;
  u32 atWaveEnd;
  s32 fromX, fromY;

  atWaveEnd = FALSE;
  wamu = TASK_DATA(gCurTask);
  s = &wamu->head;
  body = &wamu->body;
  tail = &wamu->tail;
  me = wamu->base.me;

  worldX = TO_WORLD_POS(wamu->base.meX, wamu->base.regionX);
  worldY = TO_WORLD_POS(me->y, wamu->base.regionY);

  fromX = worldX;
  fromY = worldY;

  wamu->qSwumX += Div(COS(wamu->angle & ONE_CYCLE), WAMU_EASE - me->d[3] * WAMU_EASE_LESS);
  worldX += wamu->qSwumX >> 8;
  wamu->qSwumY += Div(SIN(wamu->angle & ONE_CYCLE), WAMU_EASE);
  worldY += wamu->qSwumY >> 8;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (s->frameFlags & SPRITE_FLIP_X) {
    if (wamu->angleRising) {
      wamu->angle += WAMU_ANGLE_STEP;

      if ((u16)((wamu->angle & ONE_CYCLE) - (WAMU_ANGLE_RIGHT_LOW + 1)) < WAMU_ANGLES_BETWEEN) {
        wamu->angle = WAMU_ANGLE_RIGHT_LOW;
        wamu->angleRising = FALSE;
        atWaveEnd = TRUE;
      }
    } else {
      wamu->angle -= WAMU_ANGLE_STEP;

      if ((u16)((wamu->angle & ONE_CYCLE) - (WAMU_ANGLE_RIGHT_LOW + 1)) < WAMU_ANGLES_BETWEEN) {
        wamu->angle = WAMU_ANGLE_RIGHT_HIGH;
        wamu->angleRising = TRUE;
        atWaveEnd = TRUE;
      }
    }
  } else {
    if (wamu->angleRising) {
      wamu->angle += WAMU_ANGLE_STEP;

      if ((u32)(wamu->angle & ONE_CYCLE) > WAMU_ANGLE_LEFT_HIGH) {
        wamu->angle = WAMU_ANGLE_LEFT_HIGH;
        wamu->angleRising = FALSE;
        atWaveEnd = TRUE;
      }
    } else {
      wamu->angle -= WAMU_ANGLE_STEP_BACK;

      if ((u32)(wamu->angle & ONE_CYCLE) < WAMU_ANGLE_LEFT_LOW) {
        wamu->angle = WAMU_ANGLE_LEFT_LOW;
        wamu->angleRising = TRUE;
        atWaveEnd = TRUE;
      }
    }
  }

  wamu->worldXs[(++wamu->place) % WAMU_PLACES] = worldX;
  wamu->worldYs[WAMU_PLACE_MASK & wamu->place] = worldY;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, wamu->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if ((wamu->qSwumX >> 8) <= ((s8)me->d[0] * 8)) {
    if ((~s->frameFlags & SPRITE_FLIP_X) && atWaveEnd) {
      wamu->qSpeed = +WAMU_SPEED;
      s->frameFlags |= SPRITE_FLIP_X;
      body->frameFlags |= SPRITE_FLIP_X;
      tail->frameFlags |= SPRITE_FLIP_X;

      wamu->angle ^= WAMU_ANGLE_TURN;
    }
  } else if ((wamu->qSwumX >> 8) >= (((s8)me->d[0] + me->d[2]) * 8)) {
    if ((s->frameFlags & SPRITE_FLIP_X) && atWaveEnd) {
      wamu->qSpeed = -WAMU_SPEED;
      s->frameFlags &= ~SPRITE_FLIP_X;
      body->frameFlags &= ~SPRITE_FLIP_X;
      tail->frameFlags &= ~SPRITE_FLIP_X;

      wamu->angle ^= WAMU_ANGLE_TURN;
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  tail->x = s->x - (wamu->worldXs[(wamu->place - TAIL_BEHIND_X) & WAMU_PLACE_MASK] - gStageCamera.x);
  half = tail->x >> 1;
  worldX = wamu->worldXs[(wamu->place - TAIL_BEHIND_X) & WAMU_PLACE_MASK] - (tail->x >> 1);
  tail->x = worldX - gStageCamera.x;
  worldY = wamu->worldYs[(wamu->place - TAIL_BEHIND_Y) & WAMU_PLACE_MASK];
  tail->y = worldY - gStageCamera.y;

  UpdateSpriteAnimation(tail);
  DisplaySprite(tail);

  if (tail->hitboxes[0].index != HITBOX_INACTIVE) {
    if (BOXES_TOUCH(worldX, worldY, tail->hitboxes[0], gStagePlayer.x >> 8, gStagePlayer.y >> 8,
                    gUnknown_03005BE0.s.hitboxes[0])) {
      Coll_DamagePlayer(&gStagePlayer);
    }
  }

  tail->x = s->x - (wamu->worldXs[(wamu->place - TAIL_NEAR_BEHIND_X) & WAMU_PLACE_MASK] - gStageCamera.x);
  half = tail->x >> 1;
  worldX = wamu->worldXs[(wamu->place - TAIL_NEAR_BEHIND_X) & WAMU_PLACE_MASK] - (tail->x >> 1);
  tail->x = worldX - gStageCamera.x;
  worldY = wamu->worldYs[(wamu->place - TAIL_NEAR_BEHIND_Y) & WAMU_PLACE_MASK];
  tail->y = worldY - gStageCamera.y;

  DisplaySprite(tail);

  if (tail->hitboxes[0].index != HITBOX_INACTIVE) {
    if (BOXES_TOUCH(worldX, worldY, tail->hitboxes[0], gStagePlayer.x >> 8, gStagePlayer.y >> 8,
                    gUnknown_03005BE0.s.hitboxes[0])) {
      Coll_DamagePlayer(&gStagePlayer);
    }
  }

  body->x = s->x - (wamu->worldXs[(wamu->place - BODY_BEHIND_X) & WAMU_PLACE_MASK] - gStageCamera.x);
  half = body->x >> 1;
  worldX = wamu->worldXs[(wamu->place - BODY_BEHIND_X) & WAMU_PLACE_MASK] - (body->x >> 1);
  body->x = worldX - gStageCamera.x;
  worldY = wamu->worldYs[(wamu->place - BODY_BEHIND_Y) & WAMU_PLACE_MASK];
  body->y = worldY - gStageCamera.y;

  UpdateSpriteAnimation(body);
  DisplaySprite(body);

  if (body->hitboxes[0].index != HITBOX_INACTIVE) {
    if (BOXES_TOUCH(worldX, worldY, body->hitboxes[0], gStagePlayer.x >> 8, gStagePlayer.y >> 8,
                    gUnknown_03005BE0.s.hitboxes[0])) {
      Coll_DamagePlayer(&gStagePlayer);
    }
  }

  body->x = s->x - (wamu->worldXs[(wamu->place - BODY_NEAR_BEHIND_X) & WAMU_PLACE_MASK] - gStageCamera.x);
  half = body->x >> 1;
  worldX = wamu->worldXs[(wamu->place - BODY_NEAR_BEHIND_X) & WAMU_PLACE_MASK] - (body->x >> 1);
  body->x = worldX - gStageCamera.x;
  worldY = wamu->worldYs[(wamu->place - BODY_NEAR_BEHIND_Y) & WAMU_PLACE_MASK];
  body->y = worldY - gStageCamera.y;

  (void)half;
  DisplaySprite(body);

  if (body->hitboxes[0].index != HITBOX_INACTIVE) {
    if (BOXES_TOUCH(worldX, worldY, body->hitboxes[0], gStagePlayer.x >> 8, gStagePlayer.y >> 8,
                    gUnknown_03005BE0.s.hitboxes[0])) {
      Coll_DamagePlayer(&gStagePlayer);
    }
  }
}

/** TaskDestructor_Wamu, 0x0806F78C: the tiles of the Wamu's head, body and tail given back. */
void TaskDestructor_Wamu(struct Task *t) {
  struct Wamu *wamu = TASK_DATA(t);

  VramFree(wamu->head.graphics.dest);
  VramFree(wamu->body.graphics.dest);
  VramFree(wamu->tail.graphics.dest);
}
