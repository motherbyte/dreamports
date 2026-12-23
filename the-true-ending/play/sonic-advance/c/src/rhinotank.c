// The Rhinotank: a rhino that walks its stretch of ground from end to end, turning round at each, and that charges at
// the player when they're level with it and close in front, revving up first.
#include "core.h"
#include "stage_objects.h"
#include "task.h"

int Div(int num, int denom);
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));

extern const s16 gSineTable[];
#define COS(angle) (gSineTable[(angle) + 256])

// its sprite and the tiles it takes
#define ANIM_RHINOTANK 405
#define TILES_RHINOTANK 20
// the sprite drawn the other way round, as it faces right
#define SPRITE_FLIP_X 0x400
// its sprite's poses: walking, revving up and turning
#define POSE_WALK 0
#define POSE_REV 1
#define POSE_TURN 2
// its speed walking and charging, and how far a charge carries it past an end, in 256ths of a pixel a frame and 256ths
// of a pixel
#define RHINOTANK_SPEED 0xA0
#define RHINOTANK_CHARGE 0x300
// how far it slows each frame of a slowdown, for each frame left of it
#define RHINOTANK_SLOWING 13
// how near the player has to be in front of it, in pixels, and how far above and below it
#define RHINOTANK_SEES 80
#define RHINOTANK_SEES_ABOVE 32
#define RHINOTANK_SEES_BELOW 8
// the frames of a turn, the step through the cosine each takes, and how much of it a turn moves it, walking or charging
#define TURN_FRAMES 24
#define TURN_STEP 21
#define TURN_EASE 64
#define TURN_EASE_CHARGING 32
// the frames it revs up for
#define REV_FRAMES 25

/** The Rhinotank's task: its entity and sprite, how far the ground has moved it up or down, how far it has walked, in
 *  256ths of a pixel, the frames of its turn or rev, its speed, whether it's charging, and the frames of a slowdown,
 *  which nothing sets. */
struct Rhinotank {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s16 groundY;
  /* 0x40 */ s32 walked;
  /* 0x44 */ s16 frames;
  /* 0x46 */ s16 speed;
  /* 0x48 */ u8 charging;
  /* 0x49 */ u8 slowing;
};

void CreateEntity_Rhinotank(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Rhinotank(void);
void Task_RhinotankTurn(void);
void Task_RhinotankRev(void);

/** CreateEntity_Rhinotank, 0x0806C2B0: the Rhinotank's task for its entity and its sprite where it is in the stage,
 *  walking left. */
void CreateEntity_Rhinotank(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Rhinotank), sizeof(struct Rhinotank), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  struct Rhinotank *rhinotank = TASK_DATA(t);
  struct Sprite *s = &rhinotank->s;

  rhinotank->base.regionX = regionX;
  rhinotank->base.regionY = regionY;
  rhinotank->base.me = me;
  rhinotank->base.meX = me->x;
  rhinotank->base.id = id;

  rhinotank->speed = -RHINOTANK_SPEED;
  rhinotank->walked = 0;
  rhinotank->groundY = 0;
  rhinotank->frames = 0;
  rhinotank->charging = FALSE;
  rhinotank->slowing = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_RHINOTANK);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_RHINOTANK;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
}

/** Task_Rhinotank, 0x0806C3D8: the Rhinotank walking, kept on the ground, turning at either end of its stretch, and
 *  revving up to charge when the player is level with it and close in front. Off the screen it goes, and so it does
 *  when the player beats it. */
void Task_Rhinotank(void) {
  struct Rhinotank *rhinotank = TASK_DATA(gCurTask);
  struct Sprite *s = &rhinotank->s;
  struct MapEntity *me = rhinotank->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;
  u8 rotation;

  worldX = TO_WORLD_POS(rhinotank->base.meX, rhinotank->base.regionX);
  worldY = TO_WORLD_POS(me->y, rhinotank->base.regionY);

  fromX = worldX;
  fromY = worldY;

  rhinotank->walked += rhinotank->speed;

  if (rhinotank->slowing > 0) {
    rhinotank->slowing--;

    if (s->frameFlags & SPRITE_FLIP_X) {
      rhinotank->walked += rhinotank->slowing * RHINOTANK_SLOWING;
    } else {
      rhinotank->walked -= rhinotank->slowing * RHINOTANK_SLOWING;
    }
  }

  worldX += Div(rhinotank->walked, 0x100);
  worldY += rhinotank->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, rhinotank->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  } else {
    rhinotank->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

    if ((rhinotank->walked >> 8) <= ((s8)me->d[0] + 1) * 8) {
      if (~s->frameFlags & SPRITE_FLIP_X) {
        if (rhinotank->charging) {
          rhinotank->walked += RHINOTANK_CHARGE;
        }

        rhinotank->frames = 0;
        rhinotank->speed = +RHINOTANK_SPEED;
        s->variant = POSE_TURN;
        gCurTask->main = CODE(Task_RhinotankTurn);
      }
    } else if ((rhinotank->walked >> 8) >= (((s8)me->d[0] + me->d[2]) - 1) * 8) {
      if (s->frameFlags & SPRITE_FLIP_X) {
        if (rhinotank->charging) {
          rhinotank->walked -= RHINOTANK_CHARGE;
        }

        rhinotank->frames = 0;
        rhinotank->speed = -RHINOTANK_SPEED;
        s->variant = POSE_TURN;
        gCurTask->main = CODE(Task_RhinotankTurn);
      }
    } else if (!rhinotank->charging && (gStagePlayer.y >> 8) <= (worldY + RHINOTANK_SEES_BELOW)
               && (worldY - RHINOTANK_SEES_ABOVE <= (gStagePlayer.y >> 8))) {
      if (s->frameFlags & SPRITE_FLIP_X) {
        if (((gStagePlayer.x >> 8) >= worldX) && (worldX + RHINOTANK_SEES >= (gStagePlayer.x >> 8))) {
          rhinotank->charging = TRUE;
          rhinotank->frames = 0;
          rhinotank->speed = +RHINOTANK_CHARGE;
          s->variant = POSE_REV;
          gCurTask->main = CODE(Task_RhinotankRev);
        }
      } else {
        if (((gStagePlayer.x >> 8) <= worldX) && (worldX - RHINOTANK_SEES <= (gStagePlayer.x >> 8))) {
          rhinotank->charging = TRUE;
          rhinotank->frames = 0;
          rhinotank->speed = -RHINOTANK_CHARGE;
          s->variant = POSE_REV;
          gCurTask->main = CODE(Task_RhinotankRev);
        }
      }
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_RhinotankTurn, 0x0806C6A8: the Rhinotank turning round at an end of its stretch, sliding on less each frame
 *  along a cosine, then walking back the other way. Off the screen it goes, and so it does when the player beats it. */
void Task_RhinotankTurn(void) {
  struct Rhinotank *rhinotank = TASK_DATA(gCurTask);
  struct Sprite *s = &rhinotank->s;
  struct MapEntity *me = rhinotank->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;
  u8 rotation;

  worldX = TO_WORLD_POS(rhinotank->base.meX, rhinotank->base.regionX);
  worldY = TO_WORLD_POS(me->y, rhinotank->base.regionY);

  fromX = worldX;
  fromY = worldY;

  worldX = fromX + (rhinotank->walked >> 8);
  worldY = fromY + rhinotank->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, rhinotank->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  } else {
    s32 divisor;
    rhinotank->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

    if (rhinotank->charging) {
      divisor = TURN_EASE_CHARGING;
    } else {
      divisor = TURN_EASE;
    }

    if (s->frameFlags & SPRITE_FLIP_X) {
      rhinotank->walked += Div(COS(rhinotank->frames * TURN_STEP), divisor);
    } else {
      rhinotank->walked -= Div(COS(rhinotank->frames * TURN_STEP), divisor);
    }

    if (++rhinotank->frames == TURN_FRAMES) {
      s->variant = POSE_WALK;

      if (s->frameFlags & SPRITE_FLIP_X) {
        rhinotank->walked += rhinotank->speed;
        rhinotank->speed = -RHINOTANK_SPEED;
        s->frameFlags &= ~SPRITE_FLIP_X;
      } else {
        rhinotank->walked += rhinotank->speed;
        rhinotank->speed = +RHINOTANK_SPEED;
        s->frameFlags |= SPRITE_FLIP_X;
      }

      if (rhinotank->charging) {
        rhinotank->slowing = 0;
      }

      rhinotank->charging = FALSE;
      gCurTask->main = CODE(Task_Rhinotank);
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_RhinotankRev, 0x0806C8D8: the Rhinotank revving up on the spot, kept on the ground, then charging. Off the
 *  screen it goes, and so it does when the player beats it. */
void Task_RhinotankRev(void) {
  struct Rhinotank *rhinotank = TASK_DATA(gCurTask);
  struct Sprite *s = &rhinotank->s;
  struct MapEntity *me = rhinotank->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;
  u8 rotation;

  worldX = TO_WORLD_POS(rhinotank->base.meX, rhinotank->base.regionX);
  worldY = TO_WORLD_POS(me->y, rhinotank->base.regionY);

  fromX = worldX;
  fromY = worldY;

  worldX = fromX + (rhinotank->walked >> 8);
  worldY = fromY + rhinotank->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, rhinotank->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  } else {
    rhinotank->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));

    if (++rhinotank->frames == REV_FRAMES) {
      s->variant = POSE_WALK;
      gCurTask->main = CODE(Task_Rhinotank);
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}
