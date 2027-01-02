// The conveyor belts: a stretch with no sprite of its own that carries each character on the ground in it right or
// left, as its entity says, without pushing them into a wall. In Ice Mountain the same entity is snow that slows them.
#include "core.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "conveyor_belt.h"
#include "time_conveyor_belt.h"

// how fast the belt carries a character, in 256ths of a pixel a frame
#define BELT_SPEED 0xA0
// Ice Mountain, by its number counted from 0, whose entity is snow
#define ZONE_ICE_MOUNTAIN 3
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_DEAD 0x80
#define TILE_WIDTH 8

/** The belt's task: its entity, and which way it carries, right when not 0. */
struct ConveyorBeltMvt {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ u8 fillerC[0x30];
  /* 0x3C */ s8 type;
};

s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32));
s32 sub_803FC64(s32 x, s32 y, s32 layer);
s32 Div(s32 num, s32 denom);

/** Task_ConveyorBeltMvt, 0x08083B7C: the belt carrying each character alive and on the ground inside the box its
 *  entity gives, from its place as wide and as high as its third and fourth numbers say in tiles: right, and back out
 *  of a wall that takes them past 8 pixels on their right, or left; then either way back out of a wall that takes them
 *  past 8 pixels on their left. It goes once it's off the screen. */
void Task_ConveyorBeltMvt(void) {
  struct ConveyorBeltMvt *mvt = TASK_DATA(gCurTask);
  s16 x, y;
  struct MapEntity *me = mvt->base.me;
  s32 res;
  s32 qRes;
  s32 i;

  x = TO_WORLD_POS(mvt->base.meX, mvt->base.regionX);
  y = TO_WORLD_POS(me->y, mvt->base.regionY);

  i = 0;
  TIME_WALK_FROM(at, 0x08083B7C);
  do {
#ifndef MATCHING
    s32 playerX = PLAYER_AT(i).x >> 8, playerY = PLAYER_AT(i).y >> 8;
    s16 screenX = x - gStageCamera.x, screenY = y - gStageCamera.y;
    u32 choices = TIME_IF(TIME_FIRST, i == 0) | TIME_IF(TIME_MORE, i + 1 < (s8)gUnknown_03005088)
        | TIME_IF(BELT_ALIVE, !(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) | TIME_IF(BELT_PAST_LEFT, x <= playerX)
        | TIME_IF(BELT_BEFORE_RIGHT, x + me->d[2] * TILE_WIDTH >= playerX) | TIME_IF(BELT_PAST_TOP, y <= playerY)
        | TIME_IF(BELT_BEFORE_FOOT, y + me->d[3] * TILE_WIDTH >= playerY)
        | TIME_IF(BELT_ON_GROUND, !(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) | TIME_IF(BELT_RIGHTWARD, mvt->type != 0)
        | TIME_PLACE(x, y, screenX, screenY);
#endif

    TIME_WALK(beltRuns, at, choices);
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if ((x <= (PLAYER_AT(i).x >> 8)) && (x + me->d[2] * TILE_WIDTH >= (PLAYER_AT(i).x >> 8))
          && (y <= (PLAYER_AT(i).y >> 8)) && (y + me->d[3] * TILE_WIDTH >= (PLAYER_AT(i).y >> 8))
          && !(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
        if (mvt->type != 0) {
          PLAYER_AT(i).x += BELT_SPEED;

          res = sa2__sub_801F100((PLAYER_AT(i).x >> 8) + 8, PLAYER_AT(i).y >> 8, PLAYER_AT(i).unk27, +8,
                                 CODE(sub_803FC64));

          TIME_WALK(beltRuns, at, choices | TIME_IF(BELT_WALL, res < 0));
          if (res < 0) {
            qRes = sa2__sub_801F100((PLAYER_AT(i).x >> 8) + 8, PLAYER_AT(i).y >> 8, PLAYER_AT(i).unk27, +8,
                                    CODE(sub_803FC64))
                   << 8;
            TIME_WALK(beltRuns, at, choices);
            PLAYER_AT(i).x += qRes;
          }
        } else {
          PLAYER_AT(i).x -= BELT_SPEED;
        }

        res = sa2__sub_801F100((PLAYER_AT(i).x >> 8) - 8, PLAYER_AT(i).y >> 8, PLAYER_AT(i).unk27, -8,
                               CODE(sub_803FC64));

        TIME_WALK(beltRuns, at, choices | TIME_IF(BELT_WALL, res < 0));
        if (res < 0) {
          qRes = sa2__sub_801F100((PLAYER_AT(i).x >> 8) - 8, PLAYER_AT(i).y >> 8, PLAYER_AT(i).unk27, -8,
                                  CODE(sub_803FC64))
                 << 8;

          TIME_WALK(beltRuns, at, choices);
          // the original has the same for the partner and the player
          if (i != 0) {
            PLAYER_AT(i).x -= qRes;
          } else {
            PLAYER_AT(i).x -= qRes;
          }
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  x -= gStageCamera.x;
  y -= gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(x, y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, mvt->base.meX);

    TaskDestroy(gCurTask);
    TIME_WALK(beltRuns, at, 0);
    return;
  }
}

/** Task_SlowingSnow, 0x08083E8C: Ice Mountain's deep snow: each character alive and on the ground inside the box
 *  its entity gives, from its place as wide and as high as its third and fourth numbers say in tiles, has their
 *  ground speed cut to 95% of itself, toward zero. It goes once it's off the screen. */
void Task_SlowingSnow(void) {
  struct ConveyorBeltMvt *mvt = TASK_DATA(gCurTask);
  s16 x, y;
  struct MapEntity *me = mvt->base.me;
  s32 i;

  x = TO_WORLD_POS(mvt->base.meX, mvt->base.regionX);
  y = TO_WORLD_POS(me->y, mvt->base.regionY);

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if ((x <= (PLAYER_AT(i).x >> 8)) && (x + me->d[2] * TILE_WIDTH >= (PLAYER_AT(i).x >> 8))
          && (y <= (PLAYER_AT(i).y >> 8)) && (y + me->d[3] * TILE_WIDTH >= (PLAYER_AT(i).y >> 8))
          && !(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
        PLAYER_AT(i).speedGroundX = Div(PLAYER_AT(i).speedGroundX * 95, 100);
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  x -= gStageCamera.x;
  y -= gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(x, y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, mvt->base.meX);

    TaskDestroy(gCurTask);
    return;
  }
}

/** CreateEntity_ConveyorBelt, 0x08084038: the belt's task for its entity on the map, or in Ice Mountain the snow's,
 *  with which way it carries from the entity's first number. */
void CreateEntity_ConveyorBelt(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct ConveyorBeltMvt *mvt;
  u8 zone;

  zone = gCurrentLevel >> 1;
  if (zone == ZONE_ICE_MOUNTAIN) {
    t = TaskCreate(CODE(Task_SlowingSnow), sizeof(struct ConveyorBeltMvt), 0x2000, 0, NULL);
  } else {
    t = TaskCreate(CODE(Task_ConveyorBeltMvt), sizeof(struct ConveyorBeltMvt), 0x2000, 0, NULL);
  }

  mvt = TASK_DATA(t);

  mvt->base.regionX = regionX;
  mvt->base.regionY = regionY;
  mvt->base.me = me;
  mvt->base.meX = me->x;
  mvt->base.id = id;
  mvt->type = me->d[0];

  SET_MAP_ENTITY_INITIALIZED(me);
}
