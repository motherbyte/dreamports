// A stretch of the stage that moves the characters in it to the front layer of the stage's map, or the back one, as its
// entity says: where a loop or a path crosses another.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "spring.h"

// the stretch's entities, the one that moves to the front, in the stage and in the ring-collecting game
#define IA_TOGGLE_PLAYER_LAYER_FRONT 17
#define IA_MP_TOGGLE_PLAYER_LAYER_FRONT 12
#define GAME_MODE_COLLECT_RINGS 6

/** The stretch's task: its entity, the region it's in, and its `x` to put back. It asks for no more room than those
 *  take. */
struct TogglePlayerLayer {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ u16 regionX;
  /* 0x06 */ u16 regionY;
  /* 0x08 */ u8 meX;
};
#define TOGGLE_PLAYER_LAYER_SIZE 9

/** Task_Toggle_PlayerLayer, 0x080238CC: each character inside the stretch, as wide and high as its entity's numbers
 *  say, moved to the front layer or the back one, until the stretch is off the screen. */
void Task_Toggle_PlayerLayer(void) {
  struct TogglePlayerLayer *toggle = TASK_DATA(gCurTask);
  struct MapEntity *me = toggle->me;
  u8 meX = TASK_MEMBER(TogglePlayerLayer, gCurTask,u16, meX);
  u16 regionX = TASK_MEMBER(TogglePlayerLayer, gCurTask,u16, regionX);
  u16 regionY = TASK_MEMBER(TogglePlayerLayer, gCurTask,u16, regionY);
  s32 i;

  s16 screenX = TO_WORLD_POS(meX, regionX);
  s16 screenY = TO_WORLD_POS(me->y, regionY);

  i = 0;
  do {
    if ((screenX <= (PLAYER_AT(i).x >> 8)) && (screenX + (me->d[2] * 8) >= (PLAYER_AT(i).x >> 8))
        && (screenY <= (PLAYER_AT(i).y >> 8)) && (screenY + (me->d[3] * 8) >= (PLAYER_AT(i).y >> 8))) {
      s32 frontIndex = IA_TOGGLE_PLAYER_LAYER_FRONT;

      if (gGameMode == GAME_MODE_COLLECT_RINGS) {
        frontIndex = IA_MP_TOGGLE_PLAYER_LAYER_FRONT;
      }

      if (frontIndex == me->index) {
        if (i != 0) {
          gStagePartner.unk27 &= ~1;
        } else {
          gStagePlayer.unk27 &= ~1;
        }
      } else {
        if (i != 0) {
          gStagePartner.unk27 |= 1;
        } else {
          gStagePlayer.unk27 |= 1;
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  screenX -= gStageCamera.x;
  screenY -= gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
    me->x = meX;
    TaskDestroy(gCurTask);
  }
}

/** CreateEntity_Toggle_PlayerLayer, 0x08023A74: the stretch's task for its entity. */
void CreateEntity_Toggle_PlayerLayer(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Toggle_PlayerLayer), TOGGLE_PLAYER_LAYER_SIZE, 0x2000, 0, NULL);

  TASK_MEMBER(TogglePlayerLayer, t,u16, regionX) = regionX;
  TASK_MEMBER(TogglePlayerLayer, t,u16, regionY) = regionY;
  TASK_MEMBER(TogglePlayerLayer, t,struct MapEntity *, me) = me;
  TASK_MEMBER(TogglePlayerLayer, t,u8, meX) = me->x;
  SET_MAP_ENTITY_INITIALIZED(me);
}
