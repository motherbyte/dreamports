// A strip of ground that sends whoever runs on it to the left: a place with nothing drawn, as wide and as high as its
// entity says.
#include "core.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"

// a player's state: in the air, dead, and one more that the strip clears as it goes
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_8000 0x8000
// how fast it sends a character, in 256ths of a pixel a frame
#define SLOPE_SPEED 0x480
#define TO_WORLD_POS_INV(pos, region) ((region) * 256 + (pos) * 8)

/** The strip's task: its entity, where that is in the stage, and the strip's four sides. */
struct Interactable039 {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ s32 worldX;
  /* 0x08 */ s32 worldY;
  /* 0x0C */ s32 left;
  /* 0x10 */ s32 right;
  /* 0x14 */ s32 top;
  /* 0x18 */ s32 bottom;
  /* 0x1C */ u8 unk1C;
  /* 0x1D */ u8 meX;
};

/** Task_Interactable039Main, 0x0804E358: a frame of the strip: each character alive on the ground inside it runs left
 *  at 4.5 pixels a frame. It goes when far from the camera. */
void Task_Interactable039Main(void) {
  struct Interactable039 *ia = TASK_DATA(gCurTask);

  s32 i = 0;
  do {
    struct StagePlayer *p = PLAYER(i);

    s32 playerX = (p->x >> 8);
    s32 playerY = (p->y >> 8);

    if (IS_OUT_OF_DISPLAY_RANGE(ia->worldX, ia->worldY)) {
      p->moveState &= ~MOVESTATE_8000;
      SET_MAP_ENTITY_NOT_INITIALIZED(ia->me, ia->meX);
      TaskDestroy(gCurTask);
      return;
    }

    if ((ia->left <= playerX) && (playerX < ia->right) && (ia->top <= playerY) && (playerY < ia->bottom)) {
      if ((p->moveState & MOVESTATE_DEAD)) {
        return;
      }

      if (!(p->moveState & MOVESTATE_IN_AIR)) {
        p->speedGroundX = -SLOPE_SPEED;
      }
    }

    i++;
  } while (i < (s8)gUnknown_03005088);
}

/** CreateEntity_Interactable039, 0x0804E440: the strip's task for its entity on the map, its sides from the entity's
 *  four numbers. */
void CreateEntity_Interactable039(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Interactable039Main), sizeof(struct Interactable039), 0x2000, 0, NULL);
  struct Interactable039 *ia = TASK_DATA(t);
  s32 worldX, worldY;

  ia->me = me;
  ia->meX = me->x;
  ia->unk1C = 0;

  worldX = TO_WORLD_POS_INV(me->x, regionX);
  worldY = TO_WORLD_POS_INV(me->y, regionY);

  ia->worldX = worldX;
  ia->worldY = worldY;

  worldX += ((s8)me->d[0] * 8);
  ia->left = worldX;
  worldY += ((s8)me->d[1] * 8);
  ia->top = worldY;
  worldX += (me->d[2] * 8);
  ia->right = worldX;
  worldY += (me->d[3] * 8);
  ia->bottom = worldY;

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);
}
