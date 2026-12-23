// The waterfalls: a stretch of falling water that pushes a character in it down and splashes about them. In the
// fifth zone's the water pours hard enough to stand on, with its sound, and a character jumps out of it curled up.
#include "core.h"
#include "bouncers.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"

/** A waterfall's task: its entity, its splash, where it is, a byte for each character twice over (only ever 0 here),
 *  its entity's `x` to put back, whether its sound plays (in the fifth zone), and a byte kept as it is. */
struct Waterfall {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ struct Sprite s;
  /* 0x34 */ u16 regionX;
  /* 0x36 */ u16 regionY;
  /* 0x38 */ u8 unk38[2];
  /* 0x3A */ u8 unk3A[2];
  /* 0x3C */ u8 meX;
  /* 0x3D */ u8 sound;
  /* 0x3E */ u8 unk3E;
};

/** The task's size as the original asks for it: its last byte, without the struct's padding after it. */
#define WATERFALL_SIZE 0x3F
/** One of the task's numbers, read from the task again at each use, as the original's code does. */
#define WATERFALL(t, memberType, member) TASK_MEMBER(Waterfall, t, memberType, member)

struct MP2KPlayerState;
void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void VramFree(void *addr);
s32 Div(s32 num, s32 denom);

/** The player of the second channel of sounds, which the fifth zone's waterfall plays on. */
extern struct MP2KPlayerState gMPlayInfo_SE2;
/** Each level's splash. */
extern const u16 gUnknown_086C8C44[];

// the level's zone, and the fifth zone's
#define LEVEL_TO_ZONE(level) ((level) >> 1)
#define ZONE_5 4
// the size of the splash, in tiles
#define TILES_WATER_SPLASH 18
// the sound of the fifth zone's waterfall on a character, and the steps it fades out in
#define SE_WATERFALL 201
#define SOUND_FADE_STEPS 4
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_DEAD 0x80
#define CHARACTER_KNUCKLES 2
#define CHARACTER_AMY 3
// how a character looks: curled up, Amy's way of jumping, walking, and Knuckles gliding
#define CHARSTATE_SPIN_ATTACK 5
#define CHARSTATE_AMY_JUMP 85
#define CHARSTATE_WALK 4
#define CHARSTATE_KNUCKLES_GLIDE 62
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
// the jump and attack buttons, as the player has set them
#define BUTTON_JUMP gUnknown_030060E0[0]
#define BUTTON_ATTACK gUnknown_030060E0[1]
// how much faster a character falls each frame in the water, in 256ths of a pixel a frame
#define WATER_PUSH 16
// how fast a character jumps out of the fifth zone's, before it's halved, how far down the water takes them each frame,
// in 256ths of a pixel, how much faster a held direction moves them each frame, and the share of their speed lost
// each frame with none held
#define WATERFALL_JUMP_SPEED 0x4E0
#define WATERFALL_SINK 0xB0
#define WATERFALL_STEER 4
#define WATERFALL_SLOWING 20
// how far below the character the splash is drawn, in pixels
#define SPLASH_BELOW 10

/** Whether the character `i` is in the waterfall at `x`, `y` in the stage: across its width from `x`, in tiles, and
 *  down its height from its top, both its entity's own numbers. */
#define IN_WATERFALL(i, me, x, y)                                                                                  \
  ((x) <= (PLAYER_AT(i).x >> 8) && (x) + (me)->d[2] * 8 >= (PLAYER_AT(i).x >> 8)                                     \
   && (y) + (s8)(me)->d[1] * 8 <= (PLAYER_AT(i).y >> 8)                                                             \
   && (y) + (s8)(me)->d[1] * 8 + (me)->d[3] * 8 >= (PLAYER_AT(i).y >> 8))

/** CreateEntity_Waterfall, 0x080757F8: the waterfall's task for its entity, the fifth zone's kind there, with its
 *  level's splash. */
void CreateEntity_Waterfall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct Sprite *s;
  s32 zero;

  if (LEVEL_TO_ZONE(gCurrentLevel) == ZONE_5) {
    t = TaskCreate(CODE(Task_WaterfallZone5), WATERFALL_SIZE, 0x2000, 0, CODE(TaskDestructor_Waterfall));
  } else {
    t = TaskCreate(CODE(Task_Waterfall), WATERFALL_SIZE, 0x2000, 0, CODE(TaskDestructor_Waterfall));
  }

  // both characters' bytes cleared as one, the second pair three times, as the original does
  WATERFALL(t, u16, regionX) = regionX;
  WATERFALL(t, u16, regionY) = regionY;
  WATERFALL(t, u16, unk38) = 0;
  WATERFALL(t, u16, unk3A) = 0;
  WATERFALL(t, u16, unk3A) = 0;
  WATERFALL(t, u16, unk3A) = 0;
  WATERFALL(t, struct MapEntity *, me) = me;

  s = &WATERFALL(t, struct Sprite, s);
  WATERFALL(t, u8, sound) = 0;
  WATERFALL(t, u8, unk3E) = 0;
  WATERFALL(t, u8, meX) = me->x;

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_WATER_SPLASH);
#ifdef MATCHING
  // the original's compiler keeps this zero in a register of its own only when told to
  asm("mov %0, #0" : "=r"(zero));
#else
  zero = 0;
#endif
  s->oamFlags = SPRITE_OAM_ORDER(5);
  s->graphics.size = zero;
  s->graphics.anim = gUnknown_086C8C44[gCurrentLevel];
  s->variant = 0;
  s->animCursor = zero;
  s->qAnimDelay = zero;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_Waterfall, 0x08075910: a frame of the waterfall: each character alive in it falls faster, unless the player is
 *  Knuckles on a wall, and splashes. Off the screen it goes. */
void Task_Waterfall(void) {
  u8 meX;
  u16 regionX;
  u16 regionY;
  s16 x, y;
  u8 sound;
  u8 unk3E;
  s32 i;
  struct Sprite *s;
  struct MapEntity *me;

  me = WATERFALL(gCurTask, struct MapEntity *, me);
  meX = WATERFALL(gCurTask, u8, meX);
  regionX = WATERFALL(gCurTask, u16, regionX);
  regionY = WATERFALL(gCurTask, u16, regionY);
  s = &WATERFALL(gCurTask, struct Sprite, s);
  sound = WATERFALL(gCurTask, u8, sound);
  unk3E = WATERFALL(gCurTask, u8, unk3E);

  x = TO_WORLD_POS(meX, regionX);
  y = TO_WORLD_POS(me->y, regionY);

  x -= gStageCamera.x;
  y -= gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(x, y)) {
    s32 i = 0;
    do {
      if (WATERFALL(gCurTask, u8, unk3A[i]) == 1) {
        PLAYER_AT(i).speedAirY = Div(PLAYER_AT(i).speedAirY, 2);
      }
    } while (++i < (s8)gUnknown_03005088);

    SET_MAP_ENTITY_NOT_INITIALIZED(me, meX);
    TaskDestroy(gCurTask);
    return;
  }

  x += gStageCamera.x;
  y += gStageCamera.y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (IN_WATERFALL(i, me, x, y)) {
        if (!sub_80549FC()) {
          if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
            PLAYER_AT(i).speedAirY += WATER_PUSH;
          }
        }

        s->x = (PLAYER_AT(i).x >> 8) - gStageCamera.x;
        s->y = (PLAYER_AT(i).y >> 8) - gStageCamera.y + SPLASH_BELOW;

        UpdateSpriteAnimation(s);
        DisplaySprite(s);

        WATERFALL(gCurTask, u8, unk3A[i]) = WATERFALL(gCurTask, u8, unk38[i]);
      } else {
        WATERFALL(gCurTask, u8, unk38[i]) = 0;
        WATERFALL(gCurTask, u8, unk3A[i]) = WATERFALL(gCurTask, u8, unk38[i]);
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  WATERFALL(gCurTask, u8, sound) = sound;
  WATERFALL(gCurTask, u8, unk3E) = unk3E;
}

/** Task_WaterfallZone5, 0x08075C04: a frame of the fifth zone's waterfall: each character alive in it and not going
 *  up stands in it, with its sound. Jump jumps them out curled up; otherwise it carries them down slowly, Knuckles
 *  stops gliding, and a direction held moves them, or they slow. Its sound fades out after the last character leaves.
 *  Off the screen it goes. */
void Task_WaterfallZone5(void) {
  u8 meX;
  u16 regionX;
  u16 regionY;
  s16 x, y;
  struct Sprite *s;
  u8 sound;
  u8 unk3E;
  s32 i;
  struct MapEntity *me;

  me = WATERFALL(gCurTask, struct MapEntity *, me);
  meX = WATERFALL(gCurTask, u8, meX);
  regionX = WATERFALL(gCurTask, u16, regionX);
  regionY = WATERFALL(gCurTask, u16, regionY);
  s = &WATERFALL(gCurTask, struct Sprite, s);
  sound = WATERFALL(gCurTask, u8, sound);
  unk3E = WATERFALL(gCurTask, u8, unk3E);

  x = TO_WORLD_POS(meX, regionX);
  y = TO_WORLD_POS(me->y, regionY);

  x -= gStageCamera.x;
  y -= gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(x, y)) {
    s32 i = 0;
    do {
#ifndef MATCHING
      // The Bug fixes extra: a character alive in the water as the waterfall leaves falls half as fast, which the
      // original means to do but never sets the byte it asks (waterfalls.js, Angel Island's).
      if (sa_fixes_on()) {
        s16 worldX = (s16)(x + gStageCamera.x), worldY = (s16)(y + gStageCamera.y);
        {
          // (the test's own names, which it needs)
          s16 x = worldX, y = worldY;
          if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && IN_WATERFALL(i, me, x, y)) {
            PLAYER_AT(i).speedAirY = Div(PLAYER_AT(i).speedAirY, 2);
          }
        }
      } else
#endif
      // both characters' bytes read as one, as the original does
      if (WATERFALL(gCurTask, u16, unk3A) == 1) {
        PLAYER_AT(i).speedAirY = Div(PLAYER_AT(i).speedAirY, 2);
      }
    } while (++i < (s8)gUnknown_03005088);

    if (sound != 0) {
      m4aMPlayFadeOut(&gMPlayInfo_SE2, SOUND_FADE_STEPS);
    }

    SET_MAP_ENTITY_NOT_INITIALIZED(me, meX);
    TaskDestroy(gCurTask);
    return;
  }

  x += gStageCamera.x;
  y += gStageCamera.y;

  UpdateSpriteAnimation(s);

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (IN_WATERFALL(i, me, x, y)) {
        if ((PLAYER_AT(i).speedAirY >= 0) && !(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
          if (sound == 0) {
            sound = 1;
            m4aSongNumStart(SE_WATERFALL);
          }

          if (PLAYER_AT(i).unk3A & BUTTON_JUMP) {
            Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));

            if (PLAYER_AT(i).character != CHARACTER_AMY) {
              PLAYER_AT(i).unk40 = CHARSTATE_SPIN_ATTACK;
            } else {
              PLAYER_AT(i).unk40 = CHARSTATE_AMY_JUMP;
            }

            PLAYER_AT(i).speedAirY = -Div(WATERFALL_JUMP_SPEED, 2);
          } else {
            if (PLAYER_AT(i).character == CHARACTER_KNUCKLES) {
              if ((s8)PLAYER_AT(i).unk40 == CHARSTATE_KNUCKLES_GLIDE) {
                PLAYER_AT(i).unk40 = CHARSTATE_WALK;
                PLAYER_AT(i).speedGroundX = 0;
                PLAYER_AT(i).speedAirX = 0;

                if (PLAYER_AT(i).moveState & MOVESTATE_FACING_LEFT) {
                  PLAYER_AT(i).moveState = MOVESTATE_FACING_LEFT;
                } else {
                  PLAYER_AT(i).moveState = 0;
                }
              }

              if (PLAYER_AT(i).moveState & MOVESTATE_IN_AIR) {
                if (PLAYER_AT(i).unk3A & BUTTON_ATTACK) {
                  PLAYER_AT(i).speedGroundX = 0;
                  PLAYER_AT(i).speedAirX = 0;
                }
              } else {
                if (PLAYER_AT(i).unk3A & BUTTON_JUMP) {
                  PLAYER_AT(i).speedGroundX = 0;
                  PLAYER_AT(i).speedAirX = 0;
                }
              }
            }

            Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));

            PLAYER_AT(i).moveState &= ~MOVESTATE_IN_AIR;
            PLAYER_AT(i).moveState &= ~MOVESTATE_4;
            PLAYER_AT(i).unk40 = CHARSTATE_WALK;
            PLAYER_AT(i).y += WATERFALL_SINK;

            if (PLAYER_AT(i).speedAirY > 0) {
              PLAYER_AT(i).speedAirY = 0;
            }

            if (PLAYER_AT(i).unk38 & DPAD_LEFT) {
              PLAYER_AT(i).speedGroundX += WATERFALL_STEER;
            } else if (PLAYER_AT(i).unk38 & DPAD_RIGHT) {
              PLAYER_AT(i).speedGroundX -= WATERFALL_STEER;
            } else {
              PLAYER_AT(i).speedGroundX -= Div(PLAYER_AT(i).speedGroundX, WATERFALL_SLOWING);
            }
          }
        }

        s->x = (PLAYER_AT(i).x >> 8) - gStageCamera.x;
        s->y = (PLAYER_AT(i).y >> 8) - gStageCamera.y + SPLASH_BELOW;

        DisplaySprite(s);

        WATERFALL(gCurTask, u8, unk3A[i]) = WATERFALL(gCurTask, u8, unk38[i]);
      } else {
        if (sound == 1) {
          m4aMPlayFadeOut(&gMPlayInfo_SE2, SOUND_FADE_STEPS);
          sound = 0;
        } else if (sound != 0) {
          sound--;
        }

        WATERFALL(gCurTask, u8, unk38[i]) = 0;
        WATERFALL(gCurTask, u8, unk3A[i]) = WATERFALL(gCurTask, u8, unk38[i]);
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  WATERFALL(gCurTask, u8, sound) = sound;
  WATERFALL(gCurTask, u8, unk3E) = unk3E;
}

/** TaskDestructor_Waterfall, 0x08076214: the waterfall gone, its splash's tiles given back. */
void TaskDestructor_Waterfall(struct Task *t) {
  VramFree(WATERFALL(t, struct Sprite, s).graphics.dest);
}
