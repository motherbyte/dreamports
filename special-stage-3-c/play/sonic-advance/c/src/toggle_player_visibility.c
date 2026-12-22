// A stretch of the stage that hides the characters in it behind its layers, or shows them again, as its entity says:
// Secret Base's doors and pipes behind walls.
#include "core.h"
#include "stage_objects.h"
#include "task.h"

// the player's state that draws them behind the layers
#define MOVESTATE_BEHIND 0x100000

/** The stretch's task: its entity, and whether it hides or shows. */
struct TogglePlayerVisibility {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ u8 unused[0x30];
  /* 0x3C */ s8 hides;
};

void Task_Toggle_PlayerVisibility(void);

/** Task_Toggle_PlayerVisibility, 0x080840C0: each character alive inside the stretch, as wide and high as its
 *  entity's numbers say, hidden or shown, and each one dead shown, until the stretch is off the screen. */
void Task_Toggle_PlayerVisibility(void) {
  struct TogglePlayerVisibility *toggle = TASK_DATA(gCurTask);
  struct MapEntity *me = toggle->base.me;
  s16 worldX, worldY;
  s16 screenX, screenY;
  s32 i;

  worldX = TO_WORLD_POS(toggle->base.meX, toggle->base.regionX);
  worldY = TO_WORLD_POS(me->y, toggle->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & 0x80)) {
      if (worldX <= (PLAYER_AT(i).x >> 8) && (worldX + me->d[2] * 8) >= (PLAYER_AT(i).x >> 8)
          && worldY <= (PLAYER_AT(i).y >> 8) && (worldY + me->d[3] * 8) >= (PLAYER_AT(i).y >> 8)) {
        if (toggle->hides) {
          PLAYER_AT(i).moveState |= MOVESTATE_BEHIND;
        } else {
          PLAYER_AT(i).moveState &= ~MOVESTATE_BEHIND;
        }
      }
    } else {
      PLAYER_AT(i).moveState &= ~MOVESTATE_BEHIND;
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, toggle->base.meX);
    TaskDestroy(gCurTask);
    return;
  }
}

/** CreateEntity_Toggle_PlayerVisibility, 0x0808425C: the stretch's task for its entity, run in the order its fourth
 *  number gives, hiding when its first number says so. */
void CreateEntity_Toggle_PlayerVisibility(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Toggle_PlayerVisibility), sizeof(struct TogglePlayerVisibility),
                              0x2000 | me->d[3], 0, NULL);
  struct TogglePlayerVisibility *toggle = TASK_DATA(t);

  toggle->base.regionX = regionX;
  toggle->base.regionY = regionY;
  toggle->base.me = me;
  toggle->base.meX = me->x;
  toggle->base.id = id;

  toggle->hides = me->d[0];

  SET_MAP_ENTITY_INITIALIZED(me);
}
