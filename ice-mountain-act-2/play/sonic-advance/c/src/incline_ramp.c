// The incline ramps: a stretch at the end of a ramp that throws a character running fast enough off it up into the air,
// faster still, with the sound of a spring.
#include "core.h"
#include "bouncers.h"
#include "stage_objects.h"
#include "task.h"

void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);

/** A ramp's task: its entity, the region it's in, its `x` to put back, and whether it throws to the right. */
struct InclineRamp {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ u16 regionX;
  /* 0x06 */ u16 regionY;
  /* 0x08 */ u8 meX;
  /* 0x09 */ u8 right;
};
/** The task's size as the original asks for it, without the struct's padding after its last byte. */
#define INCLINE_RAMP_SIZE 0xA
/** One of the task's numbers, read from the task again at each use, as the original's code does. */
#define RAMP(t, memberType, member) TASK_MEMBER(InclineRamp, t, memberType, member)

// the sound of a spring
#define SE_SPRING 170
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
// how a thrown character looks
#define CHARSTATE_RAMP 17
// how fast a character has to run across to be thrown, what it adds to that, the most it lets them have, and the
// speed up it throws them at, all in 256ths of a pixel a frame
#define RAMP_SPEED 0x400
#define RAMP_BOOST 0x400
#define RAMP_TOP_SPEED 0x1100
#define RAMP_THROW (-0x800)

/** The character `i` thrown up off the ramp, its speed across raised by `boost` up to `top`, with `beyond` saying
 *  whether a speed is past it. */
#define THROW(i, boost, top, beyond)                       \
  {                                                        \
    PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;     \
    PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;            \
    PLAYER_AT(i).moveState &= ~MOVESTATE_100;              \
    PLAYER_AT(i).moveState &= ~MOVESTATE_4;                \
                                                           \
    STAND_UP(&PLAYER_AT(i));                               \
                                                           \
    PLAYER_AT(i).speedAirY = RAMP_THROW;                   \
    PLAYER_AT(i).speedAirX += (boost);                     \
                                                           \
    if (beyond(PLAYER_AT(i).speedAirX, (top))) {           \
      PLAYER_AT(i).speedAirX = (top);                      \
    }                                                      \
                                                           \
    Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));  \
    PLAYER_AT(i).unk40 = CHARSTATE_RAMP;                   \
                                                           \
    m4aSongNumStart(SE_SPRING);                            \
  }
#define ABOVE(speed, top) ((speed) > (top))
#define BELOW(speed, top) ((speed) < (top))

/** Task_InclineRamp, 0x08075324: each character alive in the stretch, running fast enough the way it throws, thrown
 *  up into the air. Off the screen it goes. */
void Task_InclineRamp(void) {
  struct MapEntity *me = RAMP(gCurTask, struct MapEntity *, me);
  u8 meX = RAMP(gCurTask, u8, meX);
  u16 regionX = RAMP(gCurTask, u16, regionX);
  u16 regionY = RAMP(gCurTask, u16, regionY);
  u8 right = RAMP(gCurTask, u8, right);
  s16 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(meX, regionX);
  worldY = TO_WORLD_POS(me->y, regionY);

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if ((worldX <= (PLAYER_AT(i).x >> 8)) && (worldX + me->d[2] * 8 >= (PLAYER_AT(i).x >> 8))
          && (worldY <= (PLAYER_AT(i).y >> 8)) && (worldY + me->d[3] * 8 >= (PLAYER_AT(i).y >> 8))) {
        if (right != 0) {
          if (PLAYER_AT(i).speedAirX > RAMP_SPEED) {
            THROW(i, +RAMP_BOOST, +RAMP_TOP_SPEED, ABOVE);
          }
        } else if (PLAYER_AT(i).speedAirX < -RAMP_SPEED) {
          THROW(i, -RAMP_BOOST, -RAMP_TOP_SPEED, BELOW);
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  worldX -= gStageCamera.x;
  worldY -= gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(worldX, worldY)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, meX);
    TaskDestroy(gCurTask);
    return;
  }
}

/** CreateEntity_InclineRamp, 0x0807578C: the ramp's task for its entity, throwing the way its first number says. */
void CreateEntity_InclineRamp(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_InclineRamp), INCLINE_RAMP_SIZE, 0x2000, 0, NULL);

  RAMP(t, u16, regionX) = regionX;
  RAMP(t, u16, regionY) = regionY;
  RAMP(t, struct MapEntity *, me) = me;
  RAMP(t, u8, right) = me->d[0];
  RAMP(t, u8, meX) = me->x;

  SET_MAP_ENTITY_INITIALIZED(me);
}
