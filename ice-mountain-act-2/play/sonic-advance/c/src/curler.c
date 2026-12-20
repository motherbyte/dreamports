// The curler: an unseen spot at the mouth of Secret Base's pipes that curls each character passing through it into a
// ball, the stage's object 96.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "curler.h"

void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);

// how far from its middle it reaches each way, in pixels
#define CURLER_REACH 8
// a player's state: curled up, and dead
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_DEAD 0x80
// the pose of a character curled up
#define CHARSTATE_SPINATTACK 5

/** The character's box as small as a ball's, 6 pixels wide and 9 high from its middle. */
#define CURL_UP(p)            \
  {                           \
    PlayerSetHeight((p), 9);  \
    (p)->unkE = 6;            \
    (p)->unkF = 9;            \
  }

/** The curler's task: its entity, room it doesn't use for a sprite, and a byte it clears. */
struct Curler {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ u8 fillerC[0x30];
  /* 0x3C */ u8 unk3C;
};

/** Task_Interactable096, 0x08091F24: each character alive within 8 pixels of the curler each way, edges in, curled
 *  into a ball: no longer flying or boosting, curled up, and as high as a ball, 9 pixels from its middle. Off the screen
 *  it goes. */
void Task_Interactable096(void) {
  struct Curler *curler = TASK_DATA(gCurTask);
  struct MapEntity *me = curler->base.me;
  s16 worldX, worldY;
  s16 screenX, screenY;
  s32 i;

  worldX = TO_WORLD_POS(curler->base.meX, curler->base.regionX);
  worldY = TO_WORLD_POS(me->y, curler->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if ((worldX - CURLER_REACH <= (PLAYER_AT(i).x >> 8)) && ((worldX + CURLER_REACH) >= (PLAYER_AT(i).x >> 8))
          && (worldY - CURLER_REACH <= (PLAYER_AT(i).y >> 8)) && ((worldY + CURLER_REACH) >= (PLAYER_AT(i).y >> 8))) {
        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));

        PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
        PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;

        CURL_UP(&PLAYER_AT(i));
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, curler->base.meX);
    TaskDestroy(gCurTask);
    return;
  }
}

/** CreateEntity_Interactable096, 0x080920F0: the curler's task for its entity on the map. */
void CreateEntity_Interactable096(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Interactable096), sizeof(struct Curler), 0x2000, 0, NULL);
  struct Curler *curler = TASK_DATA(t);

  curler->base.regionX = regionX;
  curler->base.regionY = regionY;
  curler->base.me = me;
  curler->base.meX = me->x;
  curler->base.id = id;
  curler->unk3C = 0;

  SET_MAP_ENTITY_INITIALIZED(me);
}
