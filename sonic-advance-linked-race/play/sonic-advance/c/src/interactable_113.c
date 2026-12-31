// A place that takes the buttons away: a character inside it stops hearing them, and hears them again once outside,
// as if jump and attack were held. Nothing is drawn.
#include "core.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"

// a player's state: dead, and deaf to the buttons
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IGNORE_INPUT 0x200000

/** The place's task: its entity, and which characters it holds, each a bit. */
struct Interactable113 {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ u8 filler[0x30];
  /* 0x3C */ s8 held;
}; /* 0x40 */

// The processor shifts by a register's lowest byte, and a shift of 32 or more leaves nothing, where C's is undefined:
// the loop goes on for as many characters as the act says
#ifdef MATCHING
#define SHIFT_RIGHT(value, n) ((value) >> (n))
#define HELD_BIT(n) (1 << (n))
#else
#define SHIFT_RIGHT(value, n) (((n) & 0xFF) < 32 ? (value) >> ((n) & 0xFF) : 0)
#define HELD_BIT(n) (((n) & 0xFF) < 32 ? 1 << ((n) & 0xFF) : 0)
#endif
// whether the launcher holds a character, each a bit of its number
#define GET_BIT(x, n) (SHIFT_RIGHT((x), (n)) & 1)
#define SET_BIT(x, n) ((x) |= HELD_BIT(n))
#define CLEAR_BIT(x, n) ((x) &= ~HELD_BIT(n))
/** Task_Interactable113, 0x08096828: a frame of the place: each character alive inside it stops hearing the buttons,
 *  and one it held who has left hears them again. It goes when far off and holding nobody. */
void Task_Interactable113(void) {
  struct Interactable113 *ia = TASK_DATA(gCurTask);
  struct MapEntity *me = ia->base.me;
  struct StagePlayer *player, *partner;
  s16 worldX, worldY;
  s16 screenX, screenY;
  s32 i;

  worldX = TO_WORLD_POS(ia->base.meX, ia->base.regionX);
  worldY = TO_WORLD_POS(me->y, ia->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;

  i = 0;
  player = &gStagePlayer;
  partner = &gStagePartner;
  do {
    if ((worldX <= ((PLAYER_AT(i).x) >> 8)) && ((worldX + (me->d[2] * 8)) >= ((PLAYER_AT(i).x) >> 8))
      && (worldY <= ((PLAYER_AT(i).y) >> 8)) && ((worldY + (me->d[3] * 8)) >= ((PLAYER_AT(i).y) >> 8))) {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && !GET_BIT(ia->held, i)) {
        SET_BIT(ia->held, i);
        PLAYER_AT(i).moveState |= MOVESTATE_IGNORE_INPUT;
        PLAYER_AT(i).unk3A = 0;
        PLAYER_AT(i).unk38 = 0;
      }
    } else if (GET_BIT(ia->held, i)) {
      CLEAR_BIT(ia->held, i);
      PLAYER_AT(i).moveState &= ~MOVESTATE_IGNORE_INPUT;

      PLAYER_AT(i).unk38 |= (gUnknown_030060E0[0] | gUnknown_030060E0[1]);
    }
  } while (++i < (s8)gUnknown_03005088);

  if (ia->held == 0) {
    if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, ia->base.meX);
      TaskDestroy(gCurTask);
      return;
    }
  }
}

/** CreateEntity_Interactable113, 0x08096A34: the place's task for its entity on the map, holding nobody. */
void CreateEntity_Interactable113(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Interactable113), sizeof(struct Interactable113), 0x2000, 0, NULL);
  struct Interactable113 *ia = TASK_DATA(t);

  ia->base.regionX = regionX;
  ia->base.regionY = regionY;
  ia->base.me = me;
  ia->base.meX = me->x;
  ia->base.id = id;
  ia->held = 0;

  SET_MAP_ENTITY_INITIALIZED(me);
}
