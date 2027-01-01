// The updraft: a box of air, as wide and tall as its entity says, that blows each character inside it upwards, up to
// a top speed, floating or falling as its entity's first number says, with the sound of its wind.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/toggle_player_float.c.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "toggle_player_float.h"
#include "extra_hooks.h"
#include "time_calls.h"
#include "time_toggle_player_float.h"

struct MP2KPlayerState;
void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed);
void m4aSongNumStop(u16 song);
s32 Div(s32 num, s32 denom);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
s32 sa2__sub_801F100(s32 p0, s32 p1, s32 layer, s32 p3, void *func);
s32 sa2__sub_801EC3C(s32 p0, s32 p1, s32 p2, u8 *p3);

/** The player of the second channel of sounds. */
extern struct MP2KPlayerState gMPlayInfo_SE2;

// how many characters can play an act
#define CHARACTERS_MAX 2
// the side of a tile, in pixels
#define TILE_WIDTH 8
// the sound of the wind, and the steps it fades out in
#define SE_UPDRAFT 200
#define SOUND_FADE_STEPS 4
// what the wind adds to a character's speed upwards each frame, and the most it gives, in 256ths of a pixel
#define UPDRAFT_PUSH 104
#define UPDRAFT_TOP_SPEED 0x240
// how the character looks floating in the wind, and falling in it
#define CHARSTATE_FLOATING 37
#define CHARSTATE_FALLING 17
#define CHARACTER_AMY 3
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_2000000 0x2000000
// how far under a character the ground is looked for, a tile, and how far off it has to be for them to be in the air
#define GROUND_STEP 8
#define GROUND_NEAR 4
// the speed halved on leaving, a mark never set
#define HALF 2

/** The updraft's task: its entity, the region it's in, two marks for each character that nothing sets, its entity's
 *  `x` to put back, whether its wind sounds, and a number it only keeps. */
struct PlayerFloat {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ u8 filler4[0x30];
  /* 0x34 */ u16 regionX;
  /* 0x36 */ u16 regionY;
  /* 0x38 */ u8 unk38[CHARACTERS_MAX];
  /* 0x3A */ u8 unk3A[CHARACTERS_MAX];
  /* 0x3C */ u8 meX;
  /* 0x3D */ u8 sounding;
  /* 0x3E */ u8 unk3E;
};
// the task's memory, a byte short of the struct with its padding
#define PLAYERFLOAT_DATA_SIZE 0x3F

/** Task_PlayerFloatMain, 0x0808EF90: the updraft each frame. Far from the camera it stops its sound and goes. Else
 *  each living character inside its box is pushed upwards, up to the top speed, taken off the ground and shown
 *  floating or falling, and the wind sounds while someone floats in it and fades when someone isn't. */
void Task_PlayerFloatMain(void) {
  struct PlayerFloat *toggle;
  struct MapEntity *me;
  u8 meX;
  u16 regionX;
  u16 regionY;
  u8 sounding;
  s16 x, y;
  u8 unk3E;
  s32 res;
  s32 i;

  toggle = TASK_DATA(gCurTask);
  me = toggle->me;
  meX = toggle->meX;
  regionX = TASK_MEMBER(PlayerFloat, gCurTask, u16, regionX);
  regionY = TASK_MEMBER(PlayerFloat, gCurTask, u16, regionY);
  sounding = TASK_MEMBER(PlayerFloat, gCurTask, u8, sounding);
  unk3E = TASK_MEMBER(PlayerFloat, gCurTask, u8, unk3E);

  x = TO_WORLD_POS(meX, regionX);
  y = TO_WORLD_POS(me->y, regionY);

  x -= gStageCamera.x;
  y -= gStageCamera.y;

  TIME_WALK_FROM(at, 0x0808EF90);
  TIME_WALK(floatRuns, at, TIME_PLACE(x + gStageCamera.x, y + gStageCamera.y, x, y));
  if (IS_OUT_OF_CAM_RANGE(x, y)) {
    s32 i;

    i = 0;
    do {
      TIME_WALK(floatRuns, at,
                TIME_IF(TIME_FIRST, i == 0) | TIME_IF(FLOAT_MARKED, TASK_MEMBER(PlayerFloat, gCurTask, u8, unk3A[i]) == 1)
                    | TIME_IF(TIME_MORE, i + 1 < (s8)gUnknown_03005088) | TIME_IF(FLOAT_SOUNDING, sounding == 1));
#ifndef MATCHING
      // with the bugs fixed a living character inside its box as it goes has their speed up halved, which the
      // cartridge means to do by a mark that nothing sets (floats.js)
      if (sa_fixes_on()) {
        s32 left = x + gStageCamera.x, top = y + gStageCamera.y;
        if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && (left <= (PLAYER_AT(i).x >> 8))
            && (left + me->d[2] * TILE_WIDTH >= (PLAYER_AT(i).x >> 8)) && (top <= (PLAYER_AT(i).y >> 8))
            && (top + me->d[3] * TILE_WIDTH >= (PLAYER_AT(i).y >> 8))) {
          PLAYER_AT(i).speedAirY = Div(PLAYER_AT(i).speedAirY, HALF);
        }
      } else
#endif
      if (TASK_MEMBER(PlayerFloat, gCurTask, u8, unk3A[i]) == 1) {
        TIME_DIV(PLAYER_AT(i).speedAirY, HALF);
        PLAYER_AT(i).speedAirY = Div(PLAYER_AT(i).speedAirY, HALF);
        TIME_WALK(floatRuns, at,
                  TIME_IF(TIME_FIRST, i == 0) | TIME_IF(TIME_MORE, i + 1 < (s8)gUnknown_03005088)
                      | TIME_IF(FLOAT_SOUNDING, sounding == 1));
      }
    } while (++i < (s8)gUnknown_03005088);

    if (sounding == 1) {
      m4aSongNumStop(SE_UPDRAFT);
      TIME_WALK(floatRuns, at, 0);
    }

    SET_MAP_ENTITY_NOT_INITIALIZED(me, meX);
    TaskDestroy(gCurTask);
    TIME_WALK(floatRuns, at, 0);
    return;
  }

  x += gStageCamera.x;
  y += gStageCamera.y;

  i = 0;
#define FLOAT_TIME(pushed, high)                                                                                       \
  (TIME_IF(TIME_FIRST, i == 0) | TIME_IF(FLOAT_FLOATING, (s8)PLAYER_AT(i).unk40 == CHARSTATE_FLOATING)                 \
   | TIME_IF(FLOAT_SOUNDING, sounding != 0) | TIME_IF(FLOAT_ALIVE, !(PLAYER_AT(i).moveState & MOVESTATE_DEAD))         \
   | TIME_IF(FLOAT_PAST_LEFT, x <= (PLAYER_AT(i).x >> 8))                                                              \
   | TIME_IF(FLOAT_BEFORE_RIGHT, x + me->d[2] * TILE_WIDTH >= (PLAYER_AT(i).x >> 8))                                   \
   | TIME_IF(FLOAT_PAST_TOP, y <= (PLAYER_AT(i).y >> 8))                                                               \
   | TIME_IF(FLOAT_BEFORE_FOOT, y + me->d[3] * TILE_WIDTH >= (PLAYER_AT(i).y >> 8))                                    \
   | TIME_IF(FLOAT_SILENT, (s8)me->d[0] != 0)                                                                          \
   | TIME_IF(FLOAT_FAST, PLAYER_AT(i).speedAirY - (pushed) < -UPDRAFT_TOP_SPEED)                                       \
   | TIME_IF(FLOAT_AMY, PLAYER_AT(i).character == CHARACTER_AMY) | TIME_IF(FLOAT_HIGH, high))
#define FLOAT_NEXT                                                                                                     \
  TIME_WALK_TO(0x0808F3C4, floatRuns, at, 0);                                                                          \
  TIME_WALK(floatRuns, at, TIME_IF(TIME_MORE, i + 1 < (s8)gUnknown_03005088))
  do {
    TIME_WALK(floatRuns, at, FLOAT_TIME(UPDRAFT_PUSH, FALSE));
    if ((s8)PLAYER_AT(i).unk40 != CHARSTATE_FLOATING) {
      if (sounding != 0) {
        m4aMPlayFadeOut(&gMPlayInfo_SE2, SOUND_FADE_STEPS);
        sounding = 0;
        TIME_WALK(floatRuns, at, FLOAT_TIME(UPDRAFT_PUSH, FALSE));
      }
    }

    if (PLAYER_AT(i).moveState & MOVESTATE_DEAD) {
      FLOAT_NEXT;
      continue;
    }

    if ((x <= (PLAYER_AT(i).x >> 8)) && (x + me->d[2] * TILE_WIDTH >= (PLAYER_AT(i).x >> 8))
        && (y <= (PLAYER_AT(i).y >> 8)) && (y + me->d[3] * TILE_WIDTH >= (PLAYER_AT(i).y >> 8))) {
      if (sounding == 0) {
        if ((s8)PLAYER_AT(i).unk40 != CHARSTATE_FLOATING) {
          if ((s8)me->d[0] == 0) {
            sounding = 1;
            m4aSongNumStart(SE_UPDRAFT);
            TIME_WALK(floatRuns, at, FLOAT_TIME(UPDRAFT_PUSH, FALSE));
          }
        }
      }

      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
        PLAYER_AT(i).speedAirY -= UPDRAFT_PUSH;
      }

      if (PLAYER_AT(i).speedAirY < -UPDRAFT_TOP_SPEED) {
        PLAYER_AT(i).speedAirY = -UPDRAFT_TOP_SPEED;
      }
      PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;

      if ((s8)me->d[0] == 0) {
        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
        PLAYER_AT(i).unk40 = CHARSTATE_FLOATING;
      } else {
        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
        PLAYER_AT(i).unk40 = CHARSTATE_FALLING;
      }

      TIME_WALK(floatRuns, at, FLOAT_TIME(0, FALSE));
      if (PLAYER_AT(i).character == CHARACTER_AMY) {
        PLAYER_AT(i).moveState |= MOVESTATE_2000000;
      }

      res = sa2__sub_801F100(PLAYER_AT(i).y >> 8, PLAYER_AT(i).x >> 8, PLAYER_AT(i).unk27, GROUND_STEP,
                             CODE(sa2__sub_801EC3C));

      TIME_WALK(floatRuns, at, FLOAT_TIME(0, res > GROUND_NEAR));
      if (res > GROUND_NEAR) {
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        PLAYER_AT(i).moveState &= ~MOVESTATE_100;
        PLAYER_AT(i).moveState &= ~MOVESTATE_4;
        PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
      }
      TASK_MEMBER(PlayerFloat, gCurTask, u8, unk3A[i]) = TASK_MEMBER(PlayerFloat, gCurTask, u8, unk38[i]);
    } else {
      TASK_MEMBER(PlayerFloat, gCurTask, u8, unk38[i]) = 0;
      TASK_MEMBER(PlayerFloat, gCurTask, u8, unk3A[i]) = TASK_MEMBER(PlayerFloat, gCurTask, u8, unk38[i]);
    }

    FLOAT_NEXT;
  } while (++i < (s8)gUnknown_03005088);
#undef FLOAT_TIME
#undef FLOAT_NEXT

  TASK_MEMBER(PlayerFloat, gCurTask, u8, sounding) = sounding;
  TASK_MEMBER(PlayerFloat, gCurTask, u8, unk3E) = unk3E;
}

/** CreateEntity_Toggle_PlayerFloat, 0x0808F418: the updraft's task for its entity on the map, silent, with its marks
 *  cleared. */
void CreateEntity_Toggle_PlayerFloat(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_PlayerFloatMain), PLAYERFLOAT_DATA_SIZE, 0x2000, 0, NULL);

  TASK_MEMBER(PlayerFloat, t, u16, regionX) = regionX;
  TASK_MEMBER(PlayerFloat, t, u16, regionY) = regionY;
  TASK_MEMBER(PlayerFloat, t, u16, unk38) = 0;
  TASK_MEMBER(PlayerFloat, t, u16, unk3A) = 0;
  TASK_MEMBER(PlayerFloat, t, struct MapEntity *, me) = me;
  TASK_MEMBER(PlayerFloat, t, u8, sounding) = 0;
  TASK_MEMBER(PlayerFloat, t, u8, unk3E) = 0;
  TASK_MEMBER(PlayerFloat, t, u8, meX) = me->x;

  SET_MAP_ENTITY_INITIALIZED(me);
}
