// Lava, and Secret Base's floors that hurt: a stretch that hurts each character in it, or kills them when its entity
// says so.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"

s32 Div(s32 num, s32 denom);
u32 Coll_DamagePlayer(struct StagePlayer *p);

// a character's state while an object moves them, and their item that keeps harm away
#define MOVESTATE_IA_OVERRIDE 0x400000
#define ITEM_EFFECT_INVINCIBLE 0x2

/** The stretch's task, whose numbers its code reads at their places in its memory: its entity first, then the
 *  region it's in, two numbers, and its entity's `x`. */
struct Lava {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ u8 fillerC[0x28];
  /* 0x34 */ u16 regionX;
  /* 0x36 */ u16 regionY;
  /* 0x38 */ u16 unk38;
  /* 0x3A */ u16 slows;
  /* 0x3C */ u8 meX;
  /* 0x3D */ u8 unk3D;
  /* 0x3E */ u8 unk3E;
};

void Task_Lava(void);

/** Task_Lava, 0x08093C68: each character alive in the stretch, as wide and high as its entity's numbers say, hurt,
 *  unless an object moves them or they can't be hurt, or killed when its first number says so. Off the screen it goes,
 *  halving each character's speed down when it slows them. */
void Task_Lava(void) {
  struct Lava *lava = TASK_DATA(gCurTask);
  struct MapEntity *me = lava->base.me;
  u8 meX = TASK_MEMBER(Lava, gCurTask, u8, meX);
  u16 regionX = TASK_MEMBER(Lava, gCurTask, u16, regionX);
  u16 regionY = TASK_MEMBER(Lava, gCurTask, u16, regionY);
  s16 x, y;
  s32 i;

  x = TO_WORLD_POS(meX, regionX);
  y = TO_WORLD_POS(me->y, regionY);
  x -= gStageCamera.x;
  y -= gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(x, y)) {
    i = 0;
    do {
#ifndef MATCHING
      // Bug fixes: leaving, it halves the falling speed of each character alive in it, which the cartridge keeps
      // behind a number that is never set (lava.js)
      if (sa_fixes_on()) {
        s32 left = x + gStageCamera.x, top = y + gStageCamera.y;
        if (left <= (PLAYER_AT(i).x >> 8) && (left + me->d[2] * 8) >= (PLAYER_AT(i).x >> 8)
            && top <= (PLAYER_AT(i).y >> 8) && (top + me->d[3] * 8) >= (PLAYER_AT(i).y >> 8)
            && !(PLAYER_AT(i).moveState & 0x80)) {
          PLAYER_AT(i).speedAirY = Div(PLAYER_AT(i).speedAirY, 2);
        }
      } else
#endif
      if (TASK_MEMBER(Lava, gCurTask, u16, slows) == 1) {
        PLAYER_AT(i).speedAirY = Div(PLAYER_AT(i).speedAirY, 2);
      }
    } while (++i < (s8)gUnknown_03005088);

    SET_MAP_ENTITY_NOT_INITIALIZED(me, meX);
    TaskDestroy(gCurTask);
    return;
  } else {
    x = x + gStageCamera.x;
    y = y + gStageCamera.y;

    i = 0;
    do {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE) && x <= (PLAYER_AT(i).x >> 8)
          && (x + me->d[2] * 8) >= (PLAYER_AT(i).x >> 8) && y <= (PLAYER_AT(i).y >> 8)
          && (y + me->d[3] * 8) >= (PLAYER_AT(i).y >> 8) && !(PLAYER_AT(i).moveState & 0x80)) {
        if ((s8)me->d[0] == 0) {
          if (~PLAYER_AT(i).itemEffect & ITEM_EFFECT_INVINCIBLE) {
            Coll_DamagePlayer(PLAYER(i));
          }
        } else {
          PLAYER_AT(i).moveState |= 0x80;
        }
      }
    } while (++i < (s8)gUnknown_03005088);
  }
}

/** CreateEntity_Lava, 0x08093E9C: the stretch's task for its entity, its numbers cleared as the original clears them,
 *  its last one three times over. */
void CreateEntity_Lava(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Lava), 0x3F, 0x2000, 0, NULL);

  TASK_MEMBER(Lava, t, u16, regionX) = regionX;
  TASK_MEMBER(Lava, t, u16, regionY) = regionY;
  TASK_MEMBER(Lava, t, u16, unk38) = 0;
  TASK_MEMBER(Lava, t, u16, slows) = 0;
  TASK_MEMBER(Lava, t, u16, slows) = 0;
  TASK_MEMBER(Lava, t, u16, slows) = 0;
  TASK_MEMBER(Lava, t, struct MapEntity *, base.me) = me;
  TASK_MEMBER(Lava, t, u8, unk3D) = 0;
  TASK_MEMBER(Lava, t, u8, unk3E) = 0;
  TASK_MEMBER(Lava, t, u8, meX) = me->x;

  SET_MAP_ENTITY_INITIALIZED(me);
}
