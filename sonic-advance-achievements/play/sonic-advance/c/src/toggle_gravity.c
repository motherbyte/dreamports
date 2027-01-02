// The gravity toggle: a line across or down the stage, as long as its entity says, that turns gravity over, puts it
// back or turns it upside down, as its entity's kind says, when the player crosses it.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/toggle_gravity.c.
#include "core.h"
#include "stage.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "toggle_gravity.h"
#include "time_toggle_gravity.h"
#include "time.h"

// the side of a tile, in pixels
#define TILE_WIDTH 8
// the player gone, who crosses nothing
#define MOVESTATE_DEAD 0x80
// the stage with gravity upside down
#define STAGE_FLAG_GRAVITY_INVERTED 0x80
// the kinds of a line the player crosses going left or right: turning gravity over, putting it back, and any other,
// which turns it upside down
#define UPRIGHT_TURNS_OVER 0
#define UPRIGHT_PUTS_BACK 1
// the last kind of an upright line: the kinds after it are of a line the player crosses going up or down
#define UPRIGHT_LAST 2
#define LEVEL_TURNS_OVER 3
#define LEVEL_PUTS_BACK 4

/** The toggle's task: its entity, room for a sprite it doesn't have, where the player was last frame, along the way
 *  they cross it, in 1/256 pixels, a number nothing reads, and its kind. */
struct ToggleGravity {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ u8 fillerC[0x30];
  /* 0x3C */ s32 playerWas;
  /* 0x40 */ u8 unk40;
  /* 0x41 */ u8 kind;
};

/** Task_ToggleGravity, 0x080951A4: the toggle each frame. When the living player is along its line and has gone from
 *  one side of it to the other since last frame, gravity changes as its kind says. It goes when it is far off the
 *  screen. */
void Task_ToggleGravity(void) {
  struct ToggleGravity *toggle = TASK_DATA(gCurTask);
  struct MapEntity *me = toggle->base.me;
  s16 x, y;

  x = TO_WORLD_POS(toggle->base.meX, toggle->base.regionX);
  y = TO_WORLD_POS(me->y, toggle->base.regionY);

#ifndef MATCHING
  TIME_WALK_FROM(at, 0x080951A4);
  {
    bool32 level = toggle->kind > UPRIGHT_LAST;
    s32 line = (level ? y : x) << 8, from = level ? x + (s8)me->d[0] * TILE_WIDTH : y + (s8)me->d[1] * TILE_WIDTH;
    s32 to = from + (level ? me->d[2] : me->d[3]) * TILE_WIDTH;
    s32 along = (level ? gStagePlayer.x : gStagePlayer.y) >> 8, now = level ? gStagePlayer.y : gStagePlayer.x;
    s16 screenX = x - gStageCamera.x, screenY = y - gStageCamera.y;

    TIME_WALK(toggleRuns, at,
              TIME_IF(TOGGLE_ALIVE, !(gStagePlayer.moveState & MOVESTATE_DEAD)) | TIME_IF(TOGGLE_LEVEL, level)
                  | TIME_IF(TOGGLE_BEFORE, from > along) | TIME_IF(TOGGLE_AFTER, to < along)
                  | TIME_IF(TOGGLE_WAS_PAST, toggle->playerWas > line) | TIME_IF(TOGGLE_NOW_BEFORE, now < line)
                  | TIME_IF(TOGGLE_WAS_BEFORE, toggle->playerWas < line) | TIME_IF(TOGGLE_NOW_PAST, now > line)
                  | TIME_IF(TOGGLE_TURNS_OVER, toggle->kind == (level ? LEVEL_TURNS_OVER : UPRIGHT_TURNS_OVER))
                  | TIME_IF(TOGGLE_PUTS_BACK, toggle->kind == (level ? LEVEL_PUTS_BACK : UPRIGHT_PUTS_BACK))
                  | TIME_IF(TOGGLE_INVERTED, gStageFlags & STAGE_FLAG_GRAVITY_INVERTED)
                  | TIME_PLACE(x, y, screenX, screenY));
  }
#endif

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    // each kind's code is written out twice, for crossing one way and the other, and the first of the two asks
    // whether gravity is upside down where the second asks whether it isn't: the compiler makes one of them
    u32 kind = toggle->kind;
    if (kind > UPRIGHT_LAST) {
      s32 left = x + (s8)me->d[0] * TILE_WIDTH;

      if (left <= (gStagePlayer.x >> 8) && left + me->d[2] * TILE_WIDTH >= (gStagePlayer.x >> 8)) {
        if (toggle->playerWas > (y << 8)) {
          if (gStagePlayer.y < (y << 8)) {
            if (kind == LEVEL_TURNS_OVER) {
              if (gStageFlags & STAGE_FLAG_GRAVITY_INVERTED) {
                gStageFlags &= ~STAGE_FLAG_GRAVITY_INVERTED;
              } else {
                gStageFlags |= STAGE_FLAG_GRAVITY_INVERTED;
              }
            } else if (kind == LEVEL_PUTS_BACK) {
              gStageFlags &= ~STAGE_FLAG_GRAVITY_INVERTED;
            } else {
              gStageFlags |= STAGE_FLAG_GRAVITY_INVERTED;
            }
          }
        } else if (toggle->playerWas < (y << 8)) {
          if (gStagePlayer.y > (y << 8)) {
            if (kind == LEVEL_TURNS_OVER) {
              if (!(gStageFlags & STAGE_FLAG_GRAVITY_INVERTED)) {
                gStageFlags |= STAGE_FLAG_GRAVITY_INVERTED;
              } else {
                gStageFlags &= ~STAGE_FLAG_GRAVITY_INVERTED;
              }
            } else if (kind == LEVEL_PUTS_BACK) {
              gStageFlags &= ~STAGE_FLAG_GRAVITY_INVERTED;
            } else {
              gStageFlags |= STAGE_FLAG_GRAVITY_INVERTED;
            }
          }
        }
      }

      toggle->playerWas = gStagePlayer.y;
    } else {
      s32 top = y + (s8)me->d[1] * TILE_WIDTH;

      if (top <= (gStagePlayer.y >> 8) && top + me->d[3] * TILE_WIDTH >= (gStagePlayer.y >> 8)) {
        if (toggle->playerWas > (x << 8)) {
          if (gStagePlayer.x < (x << 8)) {
            if (kind == UPRIGHT_TURNS_OVER) {
              if (gStageFlags & STAGE_FLAG_GRAVITY_INVERTED) {
                gStageFlags &= ~STAGE_FLAG_GRAVITY_INVERTED;
              } else {
                gStageFlags |= STAGE_FLAG_GRAVITY_INVERTED;
              }
            } else if (kind == UPRIGHT_PUTS_BACK) {
              gStageFlags &= ~STAGE_FLAG_GRAVITY_INVERTED;
            } else {
              gStageFlags |= STAGE_FLAG_GRAVITY_INVERTED;
            }
          }
        } else if (toggle->playerWas < (x << 8)) {
          if (gStagePlayer.x > (x << 8)) {
            if (kind == UPRIGHT_TURNS_OVER) {
              if (!(gStageFlags & STAGE_FLAG_GRAVITY_INVERTED)) {
                gStageFlags |= STAGE_FLAG_GRAVITY_INVERTED;
              } else {
                gStageFlags &= ~STAGE_FLAG_GRAVITY_INVERTED;
              }
            } else if (kind == UPRIGHT_PUTS_BACK) {
              gStageFlags &= ~STAGE_FLAG_GRAVITY_INVERTED;
            } else {
              gStageFlags |= STAGE_FLAG_GRAVITY_INVERTED;
            }
          }
        }
      }

      toggle->playerWas = gStagePlayer.x;
    }
  }

  // where it is on the screen
  x -= gStageCamera.x;
  y -= gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(x, y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, toggle->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(toggleRuns, at, 0);
  }
}

/** CreateEntity_ToggleGravity, 0x08095380: the toggle's task for its entity on the map. A line longer across than
 *  down is crossed going up or down, and any other going left or right, and it starts from where the player is. */
void CreateEntity_ToggleGravity(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  // the task starts as none, which the original's code keeps
  struct Task *t = NULL;
  struct ToggleGravity *toggle;
  TIME(0x08095380, 0x080953A8, 0x08001589u);
  t = TaskCreate(CODE(Task_ToggleGravity), sizeof(struct ToggleGravity), 0x2000, 0, NULL);
  toggle = TASK_DATA(t);
#ifndef MATCHING
  TIME(0x080953AA, 0x080953CE, me->d[2] <= me->d[3] ? 0x080953EDu : 0x080953D1u, IW, IW, IW, IW, EW, IW, IW, IW, EW,
       EW);
  if (me->d[2] > me->d[3]) TIME(0x080953D0, 0x080953DC, 0x080953F9u, EW, IW, IW);
  else TIME(0x080953EC, 0x080953F6, 0x080953F9u, EW, IW, IW);
#endif

  toggle->base.regionX = regionX;
  toggle->base.regionY = regionY;
  toggle->base.me = me;
  toggle->base.meX = me->x;
  toggle->base.id = id;
  toggle->unk40 = 0;

  if (me->d[2] > me->d[3]) {
    toggle->kind = me->d[1];
    toggle->playerWas = gStagePlayer.y;
  } else {
    toggle->kind = me->d[0];
    toggle->playerWas = gStagePlayer.x;
  }

  SET_MAP_ENTITY_INITIALIZED(me);
  TIME(0x080953F8, 0x08095408, BACK, IW, EW);
}
