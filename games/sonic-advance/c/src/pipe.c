// Pipes: an entrance that takes a character in, curled up, and carries them to where its entity says, and an exit
// that shoots them out. Each makes one task for each character in the act, and only the first draws the pipe's mouth.
#include "core.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"
#include "time_calls.h"
#include "time_pipe.h"
#include "time_told.h"

// the pipes' mouths: Secret Base's and the others', upright and lying, then Cosmic Angel's two acts'
#define ANIM_PIPE_ENTER_6_1_V 584
#define ANIM_PIPE_EXIT_6_1_V 585
#define ANIM_PIPE_ENTER_6_1_H 586
#define ANIM_PIPE_EXIT_6_1_H 587
#define ANIM_PIPE_GATE_H 588
#define ANIM_PIPE_GATE_V 589
#define ANIM_PIPE_ENTER_6_2_H 590
#define ANIM_PIPE_ENTER_6_2_V 591
// the tiles each takes
#define TILES_PIPE 70
#define TILES_PIPE_6_2_V 77
#define TILES_PIPE_6_2_H 91

// the zone and the act with their own pipes, and the Chao Hunt course that has them too
#define ZONE_COSMIC_ANGEL 5
#define LEVEL_COSMIC_ANGEL_ACT_2 11
#define LEVEL_CHAO_HUNT_D 17

#define SE_SPIN_ATTACK 109
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_20 0x20
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IGNORE_INPUT 0x200000
#define MOVESTATE_IA_OVERRIDE 0x400000
#define IS_ALIVE(p) (!((p)->moveState & MOVESTATE_DEAD))
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
#define CHARSTATE_DEAD 1
#define CHARSTATE_SPINATTACK 5
// the stage upside down
#define GRAVITY_IS_INVERTED (gStageFlags & 0x80)
// a sprite mirrored across, or up and down, and one that isn't drawn
#define PIPE_X_FLIP 0x400
#define PIPE_Y_FLIP 0x800
#define PIPE_NOT_DRAWN 0xC0000

/** An entrance's task: its entity and sprite, which character it's for, its entity's fourth number, how many frames
 *  the way takes and how many have gone, where the way starts, how far it goes, where the character was a frame ago,
 *  whether it has them, and which way its mouth faces. */
struct PipeEntrance {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 unk3C;
  /* 0x3D */ u8 unk3D;
  /* 0x3E */ u8 unk3E;
  /* 0x3F */ u8 unk3F;
  /* 0x40 */ s32 unk40;
  /* 0x44 */ s32 unk44;
  /* 0x48 */ s32 unk48;
  /* 0x4C */ s32 unk4C;
  /* 0x50 */ s32 unk50;
  /* 0x54 */ s32 unk54;
  /* 0x58 */ u8 unk58;
  /* 0x59 */ u8 unk59;
};

/** An exit's task: its entity and sprite, which character it's for, its entity's fourth number, the frames it has
 *  left, which way its mouth faces, and how fast it shoots, in 256ths of a pixel. */
struct PipeExit {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 unk3C;
  /* 0x3D */ u8 unk3D;
  /* 0x3E */ u8 unk3E;
  /* 0x3F */ u8 unk3F;
  /* 0x40 */ u16 unk40;
};

extern u16 gStageFlags;
// the buttons the player chose to jump and to attack
#define BUTTON_JUMP gUnknown_030060E0[0]
#define BUTTON_ATTACK gUnknown_030060E0[1]

s32 Div(s32 num, s32 denom);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);

void Task_PipeEntrance(void);
void Task_8095D28(void);
void Task_8095E90(void);
void Task_PipeExit(void);
void Task_809656C(void);
void Task_8096724(void);
void sub_8096104(struct Task *t);   // TaskDestructor_PipeEntrance, in secret_base_objects.c
void sub_8096890(struct Task *t);   // TaskDestructor_PipeExit, in secret_base_objects.c

/** The character curled up, 6 pixels wide and 14 high from its middle. */
#define PIPE_CURL_UP(p)        \
  {                            \
    PlayerSetHeight((p), 14);  \
    (p)->unkE = 6;             \
    (p)->unkF = 14;            \
  }

/** CreateEntity_PipeEntrance, 0x08095414: an entrance's task for each character in the act, for its entity on the
 *  map, with the way its entity's numbers say, and its mouth's sprite, of the stage's kind and turned the way it
 *  faces, which only the first has tiles for and draws. */
void CreateEntity_PipeEntrance(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  s32 i;

  i = 0;
  do {
    struct Task *t =
      TaskCreate(CODE(Task_PipeEntrance), sizeof(struct PipeEntrance), me->d[3] | 0x2000, 0, CODE(sub_8096104));
    struct PipeEntrance *pipe = TASK_DATA(t);
    struct Sprite *s = &pipe->s;

    pipe->base.regionX = regionX;
    pipe->base.regionY = regionY;
    pipe->base.me = me;
    pipe->base.meX = me->x;
    pipe->base.id = id;

    pipe->unk3C = i;
    pipe->unk3E = 20;
    pipe->unk3F = 0;
    pipe->unk40 = 0;
    pipe->unk44 = 0;
    pipe->unk50 = 0;
    pipe->unk54 = 0;
    pipe->unk48 = (s8)me->d[0] * 8;
    pipe->unk4C = (s8)me->d[1] * 8;
    pipe->unk58 = 0;
    pipe->unk3D = me->d[3];
    pipe->unk59 = me->d[2];

    s->x = TO_WORLD_POS(me->x, regionX);
    s->y = TO_WORLD_POS(me->y, regionY);

    if (pipe->unk59 == 0 || pipe->unk59 == 1) {
      s->frameFlags = 0;

      if (((gCurrentLevel >> 1) == ZONE_COSMIC_ANGEL) || (gCurrentLevel == LEVEL_CHAO_HUNT_D)) {
        if ((gCurrentLevel & 0x1) != 0) {
          s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE_6_2_V) : NULL;
          s->graphics.anim = ANIM_PIPE_ENTER_6_2_V;
          s->variant = 0;

          if (pipe->unk59 == 0) {
            s->frameFlags |= PIPE_Y_FLIP;
          }
        } else {
          s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE) : NULL;
          s->graphics.anim = ANIM_PIPE_ENTER_6_1_V;
          s->variant = 0;

          if (pipe->unk59 != 0) {
            s->frameFlags |= PIPE_Y_FLIP;
          }
        }
      } else {
        s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE) : NULL;
        s->graphics.anim = ANIM_PIPE_GATE_V;
        s->variant = 0;

        if (pipe->unk59 != 0) {
          s->frameFlags |= PIPE_Y_FLIP;
        }
      }

      s->oamFlags = SPRITE_OAM_ORDER(5);
      s->graphics.size = 0;
      s->animCursor = 0;
      s->qAnimDelay = 0;
      s->prevVariant = 0xFF;
      s->animSpeed = SPRITE_ANIM_SPEED_1;
      s->palId = 0;
      s->hitboxes[0].index = -1;
    } else {
      if (((gCurrentLevel >> 1) == ZONE_COSMIC_ANGEL) || (gCurrentLevel == LEVEL_CHAO_HUNT_D)) {
        if ((gCurrentLevel & 0x1) != 0) {
          s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE_6_2_H) : NULL;
          s->graphics.anim = ANIM_PIPE_ENTER_6_2_H;
          s->variant = 0;
        } else {
          s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE) : NULL;
          s->graphics.anim = ANIM_PIPE_ENTER_6_1_H;
          s->variant = 0;
        }
      } else {
        s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE) : NULL;
        s->graphics.anim = ANIM_PIPE_GATE_H;
        s->variant = 0;
      }

      s->oamFlags = SPRITE_OAM_ORDER(5);
      s->graphics.size = 0;
      s->animCursor = 0;
      s->qAnimDelay = 0;
      s->prevVariant = 0xFF;
      s->animSpeed = SPRITE_ANIM_SPEED_1;
      s->palId = 0;
      s->hitboxes[0].index = -1;
      s->frameFlags = 0;

      if ((pipe->unk59 & 0x1) != 0) {
        s->frameFlags = PIPE_X_FLIP;
      }
    }

    if (i != 0) {
      s->frameFlags |= PIPE_NOT_DRAWN;
    }

    UpdateSpriteAnimation(s);
  } while (++i < (s8)gUnknown_03005088);

  SET_MAP_ENTITY_INITIALIZED(me);
}

// what the runs of a pipe's way in ask, as things are now: what its touch with the player came to
#define PIPE_IN_TIME(into, res)                                                                                        \
  (TIME_IF(TIME_FIRST, pipe->unk3C == 0) | TIME_IF(PIPE_IN_ALIVE, IS_ALIVE(p))                                         \
   | TIME_IF(PIPE_IN_MOUTH, pipe->unk59 <= 1) | TIME_IF(PIPE_IN_SECOND, pipe->unk59 != 0)                              \
   | TIME_IF(PIPE_IN_ANGEL, gCurrentLevel == LEVEL_COSMIC_ANGEL_ACT_2)                                                 \
   | TIME_IF(PIPE_IN_INVERTED, GRAVITY_IS_INVERTED) | TIME_IF(PIPE_IN_INTO, into)                                      \
   | TIME_IF(PIPE_IN_ABOVE, (res) & 0x40000) | TIME_IF(PIPE_IN_THIRD, pipe->unk59 == 2)                                \
   | TIME_IF(PIPE_IN_BELOW, (res) & 0x20000) | TIME_IF(PIPE_IN_FOURTH, pipe->unk59 == 3)                               \
   | TIME_IF(PIPE_IN_RIDES, pipe->unk58) | TIME_PLACE(worldX, worldY, screenX, screenY))

/** Task_PipeEntrance, 0x080956B4: an entrance waiting for its character: once they come at its mouth from the side
 *  it faces, they curl up, stop, and are its to pull in for 90 frames. A character who has died is shown so. Off the
 *  screen it goes. */
void Task_PipeEntrance(void) {
  s32 qPlayerX, qPlayerY;
  s16 screenX, screenY;
  s32 collided;
  struct MapEntity *me;
  struct Sprite *s;
  s16 worldX;
  s16 worldY;
  struct StagePlayer *p;
  struct PipeEntrance *pipe;
  u32 mask;
  u32 res;

  pipe = TASK_DATA(gCurTask);
  me = pipe->base.me;
  s = &pipe->s;
  p = PLAYER(pipe->unk3C);

  worldX = TO_WORLD_POS(pipe->base.meX, pipe->base.regionX);
  worldY = TO_WORLD_POS(me->y, pipe->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  collided = 0;
  TIME_WALK_FROM(at, 0x080956B4);
  TIME_WALK(pipeInRuns, at, PIPE_IN_TIME(FALSE, 0));

  if (IS_ALIVE(p)) {
    if (pipe->unk59 == 0 || pipe->unk59 == 1) {
      qPlayerX = p->x;
      qPlayerY = p->y;

      if (pipe->unk59 != 0) {
        if (gCurrentLevel == LEVEL_COSMIC_ANGEL_ACT_2) {
          if (GRAVITY_IS_INVERTED) {
            mask = 0x100008;
          } else {
            mask = 0x10000;
          }

          if (TOLD(sub_80096B0(s, worldX, worldY, p), TIME_WALK(pipeInRuns, at, PIPE_IN_TIME(told & mask, 0))) & mask) {
            collided = 1;
          }
        } else {
          if (GRAVITY_IS_INVERTED) {
            mask = 0x10000;
          } else {
            mask = 0x100008;
          }

          if (TOLD(sub_80096B0(s, worldX, worldY, p), TIME_WALK(pipeInRuns, at, PIPE_IN_TIME(told & mask, 0))) & mask) {
            collided = 1;
          }
        }
      } else {
        if (gCurrentLevel == LEVEL_COSMIC_ANGEL_ACT_2) {
          if (GRAVITY_IS_INVERTED) {
            mask = 0x10000;
          } else {
            mask = 0x100008;
          }

          if (TOLD(sub_80096B0(s, worldX, worldY, p), TIME_WALK(pipeInRuns, at, PIPE_IN_TIME(told & mask, 0))) & mask) {
            collided = 1;
          }
        } else {
          if (GRAVITY_IS_INVERTED) {
            mask = 0x100008;
          } else {
            mask = 0x10000;
          }

          if (TOLD(sub_80096B0(s, worldX, worldY, p), TIME_WALK(pipeInRuns, at, PIPE_IN_TIME(told & mask, 0))) & mask) {
            collided = 1;
          }
        }
      }

      if (collided) {
        Player_TransitionCancelFlyingAndBoost(p);

        pipe->unk3F = 90;

        p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        p->moveState &= ~MOVESTATE_IN_AIR;
        p->moveState &= ~MOVESTATE_100;
        p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
        p->moveState &= ~MOVESTATE_20;
        p->moveState |= MOVESTATE_4;
        p->moveState |= MOVESTATE_IA_OVERRIDE;

        p->x = qPlayerX;
        p->y = qPlayerY;

        p->unk40 = CHARSTATE_SPINATTACK;

        p->speedAirY = 0;
        p->speedAirX = 0;
        p->speedGroundX = 0;

        p->unk6D[0] = 0;

        TIME_WALK(pipeInRuns, at, 0);
        PIPE_CURL_UP(p);

        gCurTask->main = CODE(Task_8095D28);

        p->itemEffect |= ITEM_EFFECT_HELD;
      }
    } else {
      qPlayerX = p->x;
      qPlayerY = p->y;
      res = sub_80096B0(s, worldX, worldY, p);
      TIME_WALK(pipeInRuns, at, PIPE_IN_TIME(res & 0x60000, res));

      if (res & 0x60000) {
        if ((res & 0x40000) && pipe->unk59 == 2) {
          Player_TransitionCancelFlyingAndBoost(p);

          pipe->unk3F = 90;

          p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          p->moveState |= MOVESTATE_IN_AIR;
          p->moveState &= ~MOVESTATE_100;
          p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
          p->moveState &= ~MOVESTATE_20;
          p->moveState |= MOVESTATE_4;
          p->moveState |= MOVESTATE_IA_OVERRIDE;

          p->x = qPlayerX;
          p->y = qPlayerY;

          p->unk40 = CHARSTATE_SPINATTACK;

          p->speedAirY = 0;
          p->speedAirX = 0;
          p->speedGroundX = 0;

          p->unk6D[0] = 0;

          TIME_WALK(pipeInRuns, at, 0);
          PIPE_CURL_UP(p);

          gCurTask->main = CODE(Task_8095D28);

          p->itemEffect |= ITEM_EFFECT_HELD;
        } else if ((res & 0x20000) && pipe->unk59 == 3) {
          pipe->unk3F = 90;

          Player_TransitionCancelFlyingAndBoost(p);

          p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          p->moveState |= MOVESTATE_IN_AIR;
          p->moveState &= ~MOVESTATE_100;
          p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
          p->moveState &= ~MOVESTATE_20;
          p->moveState |= MOVESTATE_4;
          p->moveState |= MOVESTATE_IA_OVERRIDE;

          p->x = qPlayerX;
          p->y = qPlayerY;

          p->unk40 = CHARSTATE_SPINATTACK;

          p->speedAirY = 0;
          p->speedAirX = 0;
          p->speedGroundX = 0;

          p->unk6D[0] = 0;

          TIME_WALK(pipeInRuns, at, 0);
          PIPE_CURL_UP(p);

          gCurTask->main = CODE(Task_8095D28);

          p->itemEffect |= ITEM_EFFECT_HELD;
        }
      }
    }
  } else {
    Player_TransitionCancelFlyingAndBoost(p);

    p->moveState |= MOVESTATE_DEAD;
    p->unk40 = CHARSTATE_DEAD;
  }

  TIME_WALK_TO(0x080959A8, pipeInRuns, at, 0);
  TIME_WALK(pipeInRuns, at, PIPE_IN_TIME(FALSE, 0));
  if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
    if (pipe->unk58) {
      p->moveState &= ~MOVESTATE_IA_OVERRIDE;
    }

    if (pipe->unk3C == 0) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, pipe->base.meX);
    }

    TaskDestroy(gCurTask);
    TIME_WALK(pipeInRuns, at, 0);
    return;
  }

  UpdateSpriteAnimation(s);
  TIME_WALK(pipeInRuns, at, PIPE_IN_TIME(FALSE, 0));

  if (pipe->unk3C == 0) {
    DisplaySprite(s);
    TIME_WALK(pipeInRuns, at, 0);
  }
}

/** Task_8095D28, 0x08095A30: an entrance pulling its character to its middle, a pixel and a half a frame each way,
 *  for 90 frames, with the spin's sound halfway, then sending them on their way. */
void Task_8095D28(void) {
  struct PipeEntrance *pipe = TASK_DATA(gCurTask);
  struct MapEntity *me = pipe->base.me;
  struct Sprite *s = &pipe->s;
  struct StagePlayer *p = PLAYER(pipe->unk3C);
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(pipe->base.meX, pipe->base.regionX);
  worldY = TO_WORLD_POS(me->y, pipe->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK_FROM(at, 0x08095A30);
  TIME_WALK(pipeLineRuns, at,
            TIME_IF(TIME_FIRST, pipe->unk3C == 0) | TIME_IF(PIPE_LINE_ALIVE, IS_ALIVE(p))
                | TIME_IF(PIPE_LINE_WAITS, pipe->unk3F != 0) | TIME_IF(PIPE_LINE_LEVEL_DOWN, p->y == worldY << 8)
                | TIME_IF(PIPE_LINE_ABOVE, p->y < worldY << 8)
                | TIME_IF(PIPE_LINE_PASSES_DOWN,
                          p->y < worldY << 8 ? p->y + 0x180 > worldY << 8 : p->y - 0x180 < worldY << 8)
                | TIME_IF(PIPE_LINE_LEVEL_ACROSS, p->x == worldX << 8) | TIME_IF(PIPE_LINE_LEFT, p->x < worldX << 8)
                | TIME_IF(PIPE_LINE_PASSES_ACROSS,
                          p->x < worldX << 8 ? p->x + 0x180 > worldX << 8 : p->x - 0x180 < worldX << 8)
                | TIME_IF(PIPE_LINE_HALFWAY, pipe->unk3F == 46));
  if (IS_ALIVE(p)) {
    if (pipe->unk3F != 0) {
      if (p->y != (worldY << 8)) {
        if (p->y < (worldY << 8)) {
          p->y += 0x180;

          if (p->y > (worldY << 8)) {
            p->y = (worldY << 8);
          }
        } else {
          p->y -= 0x180;

          if (p->y < (worldY << 8)) {
            p->y = (worldY << 8);
          }
        }
      }

      if (p->x != (worldX << 8)) {
        if (p->x < (worldX << 8)) {
          p->x += 0x180;

          if (p->x > (worldX << 8)) {
            p->x = (worldX << 8);
          }
        } else {
          p->x -= 0x180;

          if (p->x < (worldX << 8)) {
            p->x = (worldX << 8);
          }
        }
      }

      if (--pipe->unk3F == 45) {
        m4aSongNumStart(SE_SPIN_ATTACK);
        TIME_WALK(pipeLineRuns, at, 0);
      }
    } else {
      pipe->unk40 = worldX;
      pipe->unk44 = worldY;
      pipe->unk58 = 1;
      p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;

      gCurTask->main = CODE(Task_8095E90);
    }

    Player_TransitionCancelFlyingAndBoost(p);
    TIME_WALK(pipeLineRuns, at, 0);
    p->unk40 = CHARSTATE_SPINATTACK;
  } else {
    p->moveState &= ~MOVESTATE_IA_OVERRIDE;
  }

  UpdateSpriteAnimation(s);
  TIME_WALK(pipeLineRuns, at, TIME_IF(TIME_FIRST, pipe->unk3C == 0));

  if (pipe->unk3C == 0) {
    DisplaySprite(s);
    TIME_WALK(pipeLineRuns, at, 0);
  }
}

/** Task_8095E90, 0x08095B98: an entrance carrying its character along its way, a part of it each frame, and letting
 *  go at the end, or when another pipe has taken them or they've died. With nobody, it waits again, or goes when off
 *  the screen. */
void Task_8095E90(void) {
  struct Sprite *s;
  s16 screenX, screenY;
  s16 worldX, worldY;
  struct StagePlayer *p;
  struct PipeEntrance *pipe = TASK_DATA(gCurTask);
  struct MapEntity *me = pipe->base.me;

  s = &pipe->s;
  p = PLAYER(pipe->unk3C);

  worldX = TO_WORLD_POS(pipe->base.meX, pipe->base.regionX);
  worldY = TO_WORLD_POS(me->y, pipe->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK_FROM(at, 0x08095B98);
#define PIPE_RIDE_TIME                                                                                                 \
  (TIME_IF(TIME_FIRST, pipe->unk3C == 0) | TIME_IF(PIPE_RIDE_RIDES, pipe->unk58)                                       \
   | TIME_IF(PIPE_RIDE_ALIVE, IS_ALIVE(p)) | TIME_IF(PIPE_RIDE_HERE, (s8)p->unk6D[0] == pipe->unk3D)                   \
   | TIME_PLACE(worldX, worldY, screenX, screenY))
  TIME_WALK(pipeRideRuns, at, PIPE_RIDE_TIME, (u32)pipe->unk48);
  if (pipe->unk58) {
    if (IS_ALIVE(p)) {
      if ((s8)p->unk6D[0] == pipe->unk3D) {
        s32 alongX = Div(pipe->unk48 * pipe->unk3F, pipe->unk3E);
        s32 alongY;

        TIME_DIV(pipe->unk48 * pipe->unk3F, pipe->unk3E);
        TIME_WALK(pipeRideRuns, at, PIPE_RIDE_TIME, (u32)pipe->unk4C);
        alongY = Div(pipe->unk4C * pipe->unk3F, pipe->unk3E);
        TIME_DIV(pipe->unk4C * pipe->unk3F, pipe->unk3E);

        p->x = (pipe->unk40 + alongX) << 8;
        p->y = (pipe->unk44 + alongY) << 8;
        p->speedAirY = p->y - pipe->unk54;
        p->speedGroundX = p->x - pipe->unk50;
        p->speedAirX = p->speedGroundX;

        pipe->unk3F++;
        TIME_WALK(pipeRideRuns, at,
                  PIPE_RIDE_TIME | TIME_IF(PIPE_RIDE_ACROSS_THERE, (p->x >> 8) == pipe->unk40 + pipe->unk48)
                      | TIME_IF(PIPE_RIDE_DOWN_THERE, (p->y >> 8) == pipe->unk44 + pipe->unk4C));

        if (((p->x >> 8) == pipe->unk40 + pipe->unk48) && ((p->y >> 8) == pipe->unk44 + pipe->unk4C)) {
          if ((s8)p->unk6D[0] == pipe->unk3D) {
            p->moveState &= ~MOVESTATE_IA_OVERRIDE;
            gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;
          }

          pipe->unk58 = 0;
          p->itemEffect |= ITEM_EFFECT_HELD;
        } else {
          Player_TransitionCancelFlyingAndBoost(p);

          do {
            p->moveState |= MOVESTATE_IA_OVERRIDE;
            p->unk40 = CHARSTATE_SPINATTACK;

            TIME_WALK(pipeRideRuns, at, PIPE_RIDE_TIME);
            PIPE_CURL_UP(p);
            TIME_WALK(pipeRideRuns, at, PIPE_RIDE_TIME);
          } while (0);

          pipe->unk58 = 1;
        }

        pipe->unk50 = p->x;
        pipe->unk54 = p->y;
      } else {
        pipe->unk58 = 0;
      }
    } else {
      pipe->unk58 = 0;
      p->moveState &= ~MOVESTATE_IA_OVERRIDE;
    }
  } else {
    gCurTask->main = CODE(Task_PipeEntrance);

    if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
      if (pipe->unk58) {
        if ((s8)p->unk6D[0] == pipe->unk3D) {
          p->moveState &= ~MOVESTATE_IA_OVERRIDE;
          gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;
        }
      }

      if (pipe->unk3C == 0) {
        SET_MAP_ENTITY_NOT_INITIALIZED(me, pipe->base.meX);
      }

      TaskDestroy(gCurTask);
      TIME_WALK(pipeRideRuns, at, 0);
      return;
    }
  }

  TIME_WALK_TO(0x08095DE4, pipeRideRuns, at, 0);
  TIME_WALK(pipeRideRuns, at, 0);
  UpdateSpriteAnimation(s);
  TIME_WALK(pipeRideRuns, at, PIPE_RIDE_TIME);

  if (pipe->unk3C == 0) {
    DisplaySprite(s);
    TIME_WALK(pipeRideRuns, at, 0);
#undef PIPE_RIDE_TIME
  }
}

/** CreateEntity_PipeExit, 0x08095E30: an exit's task for each character in the act, for its entity on the map, as
 *  fast as its second number says, and its mouth's sprite, of the stage's kind and turned the way it faces, which
 *  only the first has tiles for and draws. */
void CreateEntity_PipeExit(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  s32 i;

  i = 0;
  do {
    struct Task *t = TaskCreate(CODE(Task_PipeExit), sizeof(struct PipeExit), me->d[3] | 0x2000, 0, CODE(sub_8096890));
    struct PipeExit *pipe = TASK_DATA(t);
    struct Sprite *s = &pipe->s;

    pipe->base.regionX = regionX;
    pipe->base.regionY = regionY;
    pipe->base.me = me;
    pipe->base.meX = me->x;
    pipe->base.id = id;

    pipe->unk3C = i;
    pipe->unk3E = 0;
    pipe->unk3D = me->d[3];
    pipe->unk3F = me->d[2];
    pipe->unk40 = ((s8)me->d[1] * 8) * 8;

    s->x = TO_WORLD_POS(me->x, regionX);
    s->y = TO_WORLD_POS(me->y, regionY);

    s->oamFlags = SPRITE_OAM_ORDER(5);

    if (pipe->unk3F == 0 || pipe->unk3F == 1) {
      if (((gCurrentLevel >> 1) == ZONE_COSMIC_ANGEL) || (gCurrentLevel == LEVEL_CHAO_HUNT_D)) {
        if ((gCurrentLevel & 0x1) != 0) {
          s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE_6_2_V) : NULL;
          s->graphics.anim = ANIM_PIPE_ENTER_6_2_V;
          s->variant = 1;
        } else {
          s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE) : NULL;
          s->graphics.anim = ANIM_PIPE_EXIT_6_1_V;
          s->variant = 0;
        }
      } else {
        s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE) : NULL;
        s->graphics.anim = ANIM_PIPE_GATE_V;
        s->variant = 1;
      }

      s->graphics.size = 0;
      s->animCursor = 0;
      s->qAnimDelay = 0;
      s->prevVariant = 0xFF;
      s->animSpeed = SPRITE_ANIM_SPEED_1;
      s->palId = 0;
      s->hitboxes[0].index = -1;
      s->frameFlags = SPRITE_PRIORITY(0);

      if (pipe->unk3F != 0) {
        s->frameFlags |= PIPE_Y_FLIP;
      }
    } else {
      if (((gCurrentLevel >> 1) == ZONE_COSMIC_ANGEL) || (gCurrentLevel == LEVEL_CHAO_HUNT_D)) {
        if ((gCurrentLevel & 0x1) != 0) {
          s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE_6_2_H) : NULL;
          s->graphics.anim = ANIM_PIPE_ENTER_6_2_H;
          s->variant = 1;
        } else {
          s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE) : NULL;
          s->graphics.anim = ANIM_PIPE_EXIT_6_1_H;
          s->variant = 0;
        }
      } else {
        s->graphics.dest = (i == 0) ? VramMalloc(TILES_PIPE) : NULL;
        s->graphics.anim = ANIM_PIPE_GATE_H;
        s->variant = 1;
      }

      s->graphics.size = 0;
      s->animCursor = 0;
      s->qAnimDelay = 0;
      s->prevVariant = 0xFF;
      s->animSpeed = SPRITE_ANIM_SPEED_1;
      s->palId = 0;
      s->hitboxes[0].index = -1;
      s->frameFlags = 0;

      if ((pipe->unk3F & 0x1) != 0) {
        s->frameFlags = PIPE_X_FLIP;
      }
    }

    if (i != 0) {
      s->frameFlags |= PIPE_NOT_DRAWN;
    }

    UpdateSpriteAnimation(s);
  } while (++i < (s8)gUnknown_03005088);

  SET_MAP_ENTITY_INITIALIZED(me);
}

/** Task_809656C, 0x08096274: an exit pulling its character to its middle, a pixel and a half a frame each way, for
 *  the frames it has left, then giving them its speed the way its mouth faces, for 15 frames. */
void Task_809656C(void) {
  struct PipeExit *pipe = TASK_DATA(gCurTask);
  struct MapEntity *me = pipe->base.me;
  struct Sprite *s = &pipe->s;
  struct StagePlayer *p = PLAYER(pipe->unk3C);
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(pipe->base.meX, pipe->base.regionX);
  worldY = TO_WORLD_POS(me->y, pipe->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_ALIVE(p)) {
    if (pipe->unk3E != 0) {
      if (p->y != (worldY << 8)) {
        if (p->y < (worldY << 8)) {
          p->y += 0x180;

          if (p->y > (worldY << 8)) {
            p->y = (worldY << 8);
          }
        } else {
          p->y -= 0x180;

          if (p->y < (worldY << 8)) {
            p->y = (worldY << 8);
          }
        }
      }

      if (p->x != (worldX << 8)) {
        if (p->x < (worldX << 8)) {
          p->x += 0x180;

          if (p->x > (worldX << 8)) {
            p->x = (worldX << 8);
          }
        } else {
          p->x -= 0x180;

          if (p->x < (worldX << 8)) {
            p->x = (worldX << 8);
          }
        }
      }

      --pipe->unk3E;
    } else {
      if (pipe->unk3F == 0 || pipe->unk3F == 1) {
        if (pipe->unk3F & 0x1) {
          p->speedAirY = -pipe->unk40;
          p->speedAirX = 0;
          p->speedGroundX = 0;
        } else {
          p->speedAirY = +pipe->unk40;
          p->speedAirX = 0;
          p->speedGroundX = 0;
        }

        pipe->unk3E = 15;
      } else {
        if (pipe->unk3F & 0x1) {
          p->moveState |= MOVESTATE_FACING_LEFT;
          p->speedAirY = 0;
          p->speedAirX = -pipe->unk40;
          p->speedGroundX = -pipe->unk40;
        } else {
          p->moveState &= ~MOVESTATE_FACING_LEFT;
          p->speedAirY = 0;
          p->speedAirX = +pipe->unk40;
          p->speedGroundX = +pipe->unk40;
        }

        pipe->unk3E = 15;
      }

      gCurTask->main = CODE(Task_8096724);
    }

    Player_TransitionCancelFlyingAndBoost(p);
    p->unk40 = CHARSTATE_SPINATTACK;
    p->moveState |= MOVESTATE_IN_AIR;
  }

  UpdateSpriteAnimation(s);

  if (pipe->unk3C == 0) {
    DisplaySprite(s);
  }
}

/** Task_8096724, 0x0809642C: an exit moving its character out at its speed for 15 frames, then letting them go, with
 *  the jump and attack buttons held for them. After that it waits again, or goes when off the screen. */
void Task_8096724(void) {
  struct PipeExit *pipe = TASK_DATA(gCurTask);
  struct MapEntity *me = pipe->base.me;
  struct Sprite *s = &pipe->s;
  struct StagePlayer *p = PLAYER(pipe->unk3C);
  s16 worldX, worldY;
  s16 screenX, screenY;

  worldX = TO_WORLD_POS(pipe->base.meX, pipe->base.regionX);
  worldY = TO_WORLD_POS(me->y, pipe->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK_FROM(at, 0x0809642C);
  TIME_WALK(pipeLeaveRuns, at,
            TIME_IF(TIME_FIRST, pipe->unk3C == 0) | TIME_IF(PIPE_LEAVE_FLIES, pipe->unk3E != 0)
                | TIME_IF(PIPE_LEAVE_ALIVE, IS_ALIVE(p)) | TIME_IF(PIPE_LEAVE_LAST, pipe->unk3E == 1)
                | TIME_PLACE(worldX, worldY, screenX, screenY));
  if (pipe->unk3E != 0) {
    if (IS_ALIVE(p)) {
      pipe->unk3E--;

      p->x += p->speedAirX;
      p->y += p->speedAirY;

      if (pipe->unk3E == 0) {
        p->moveState &= ~MOVESTATE_IGNORE_INPUT;
        p->unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);
        p->unk6D[0] = 0x7F;
        p->moveState &= ~MOVESTATE_IA_OVERRIDE;
        p->itemEffect &= ~ITEM_EFFECT_HELD;
      }
    }
  } else {
    gCurTask->main = CODE(Task_PipeExit);

    if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
      if (pipe->unk3C == 0) {
        SET_MAP_ENTITY_NOT_INITIALIZED(me, pipe->base.meX);
      }

      TaskDestroy(gCurTask);
      TIME_WALK(pipeLeaveRuns, at, 0);
      return;
    }
  }

  UpdateSpriteAnimation(s);
  TIME_WALK(pipeLeaveRuns, at, TIME_IF(TIME_FIRST, pipe->unk3C == 0));

  if (pipe->unk3C == 0) {
    DisplaySprite(s);
    TIME_WALK(pipeLeaveRuns, at, 0);
  }
}

/** Task_PipeExit, 0x080960A8: an exit waiting. A character an entrance carries, on an earlier pipe than this, who
 *  touches its mouth is taken to its middle, curled up and still, with no buttons held; anyone else meets it as
 *  something solid. A character who died is let go. It goes once it's off the screen, and only the first is drawn. */
void Task_PipeExit(void) {
  struct PipeExit *pipe = TASK_DATA(gCurTask);
  struct MapEntity *me = pipe->base.me;
  struct Sprite *s = &pipe->s;
  struct StagePlayer *p = PLAYER(pipe->unk3C);
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(pipe->base.meX, pipe->base.regionX);
  worldY = TO_WORLD_POS(me->y, pipe->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK_FROM(at, 0x080960A8);
  TIME_WALK(pipeOutRuns, at,
            TIME_IF(TIME_FIRST, pipe->unk3C == 0) | TIME_IF(PIPE_OUT_ALIVE, IS_ALIVE(p))
                | TIME_IF(PIPE_OUT_LED, p->moveState & MOVESTATE_IA_OVERRIDE)
                | TIME_IF(PIPE_OUT_BEFORE, (s8)p->unk6D[0] < pipe->unk3D));
  if (IS_ALIVE(p)) {
    if (p->moveState & MOVESTATE_IA_OVERRIDE) {
      if ((s8)p->unk6D[0] < pipe->unk3D) {
        if (TOLD(Coll_Player_Entity_Intersection(s, worldX, worldY, p),
                 TIME_WALK(pipeOutRuns, at, TIME_IF(PIPE_OUT_INTO, told)))) {
          pipe->unk3E = 0;
          Player_TransitionCancelFlyingAndBoost(p);
          p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          p->moveState &= ~MOVESTATE_IN_AIR;
          p->moveState &= ~MOVESTATE_100;
          p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
          p->moveState &= ~MOVESTATE_20;
          p->moveState |= MOVESTATE_4;
          p->moveState |= MOVESTATE_IA_OVERRIDE;

          p->unk40 = CHARSTATE_SPINATTACK;

          p->y = worldY << 8;
          p->x = worldX << 8;
          p->speedAirY = 0;
          p->speedAirX = 0;
          p->speedGroundX = 0;
          p->unk38 = 0;
          p->unk3A = 0;
          p->unk6D[0] = 0x7F;

          TIME_WALK(pipeOutRuns, at, 0);
          PIPE_CURL_UP(p);

          gCurTask->main = CODE(Task_809656C);
          p->itemEffect |= ITEM_EFFECT_HELD;
        }
      }
    } else {
      sub_80096B0(s, worldX, worldY, p);
    }
  } else {
    Player_TransitionCancelFlyingAndBoost(p);
    p->moveState |= MOVESTATE_DEAD;
    p->unk40 = CHARSTATE_DEAD;
  }

  TIME_WALK_TO(0x08096208, pipeOutRuns, at, 0);
  TIME_WALK(pipeOutRuns, at, TIME_IF(TIME_FIRST, pipe->unk3C == 0) | TIME_PLACE(worldX, worldY, s->x, s->y));
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    if (pipe->unk3C == 0) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, pipe->base.meX);
    }
    TaskDestroy(gCurTask);
    TIME_WALK(pipeOutRuns, at, 0);
    return;
  }

  UpdateSpriteAnimation(s);
  TIME_WALK(pipeOutRuns, at, TIME_IF(TIME_FIRST, pipe->unk3C == 0));

  if (pipe->unk3C == 0) {
    DisplaySprite(s);
    TIME_WALK(pipeOutRuns, at, 0);
  }
}
