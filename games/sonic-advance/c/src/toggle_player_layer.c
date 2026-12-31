// A stretch of the stage that moves the characters in it to the front layer of the stage's map, or the back one, as its
// entity says: where a loop or a path crosses another.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "spring.h"
#include "time_objects.h"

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

  TIME(0x080238CC, 0x0802392E, 0x08023931u, IW, IW, IW, IW, IW, IW, EW);
  i = 0;
  do {
#ifndef MATCHING
    // (for the console's time: the place across and down that keep a character out, each as the partner or the player)
    {
      int a = screenX > (PLAYER_AT(i).x >> 8), b = screenX + (me->d[2] * 8) < (PLAYER_AT(i).x >> 8);
      int c = screenY > (PLAYER_AT(i).y >> 8), d = screenY + (me->d[3] * 8) < (PLAYER_AT(i).y >> 8);

      TIME(0x08023930, 0x08023932, i == 0 ? 0x08023955u : 0x08023935u);
      if (i == 0) TIME(0x08023954, 0x0802395C, a ? 0x08023A07u : 0x0802395Fu, IW);
      else TIME(0x08023934, 0x0802393A, a ? 0x0802393Du : 0x0802395Fu, IW);
      if (i != 0 && a) TIME(0x0802393C, 0x0802393E, 0x08023A07u);
      if (a) goto next;
      TIME(0x0802395E, 0x08023968, i == 0 ? 0x08023977u : 0x0802396Bu, EW);
      if (i == 0) TIME(0x08023976, 0x0802397E, b ? 0x08023A07u : 0x08023981u, IW);
      else TIME(0x0802396A, 0x08023970, b ? 0x08023973u : 0x08023981u, IW);
      if (i != 0 && b) TIME(0x08023972, 0x08023974, 0x08023A07u);
      if (b) goto next;
      TIME(0x08023980, 0x08023988, i == 0 ? 0x08023995u : 0x0802398Bu);
      if (i == 0) TIME(0x08023994, 0x0802399A, c ? 0x08023A07u : 0x0802399Du, IW);
      else TIME(0x0802398A, 0x08023990, c ? 0x08023993u : 0x0802399Du, IW);
      if (i != 0 && c) TIME(0x08023992, 0x08023992, 0x08023A07u);
      if (c) goto next;
      TIME(0x0802399C, 0x080239A6, i == 0 ? 0x080239B3u : 0x080239A9u, EW);
      if (i == 0) TIME(0x080239B2, 0x080239B8, d ? 0x08023A07u : 0x080239BBu, IW);
      else TIME(0x080239A8, 0x080239AE, d ? 0x080239B1u : 0x080239BBu, IW);
      if (i != 0 && d) TIME(0x080239B0, 0x080239B0, 0x08023A07u);
    }
  next:
#endif
    if ((screenX <= (PLAYER_AT(i).x >> 8)) && (screenX + (me->d[2] * 8) >= (PLAYER_AT(i).x >> 8))
        && (screenY <= (PLAYER_AT(i).y >> 8)) && (screenY + (me->d[3] * 8) >= (PLAYER_AT(i).y >> 8))) {
      s32 frontIndex = IA_TOGGLE_PLAYER_LAYER_FRONT;

      if (gGameMode == GAME_MODE_COLLECT_RINGS) {
        frontIndex = IA_MP_TOGGLE_PLAYER_LAYER_FRONT;
      }
#ifndef MATCHING
      TIME(0x080239BA, 0x080239C2, gGameMode == GAME_MODE_COLLECT_RINGS ? 0x080239C5u : 0x080239C7u, IW);
      if (gGameMode == GAME_MODE_COLLECT_RINGS) TIME(0x080239C4, 0x080239C4, 0x080239C7u);
      TIME(0x080239C6, 0x080239CA, frontIndex == me->index ? 0x080239CDu : 0x080239EBu, EW);
      if (frontIndex == me->index) {
        TIME(0x080239CC, 0x080239CE, i == 0 ? 0x080239E1u : 0x080239D1u);
        if (i == 0) TIME(0x080239E0, 0x080239E8, 0x08023A03u, IW);
        else TIME(0x080239D0, 0x080239DA, 0x08023A05u, IW);
      } else {
        TIME(0x080239EA, 0x080239EC, i == 0 ? 0x080239FBu : 0x080239EFu);
        if (i == 0) TIME(0x080239FA, 0x08023A00, 0x08023A03u, IW);
        else TIME(0x080239EE, 0x080239F8, 0x08023A05u, IW);
      }
      if (i == 0) TIME(0x08023A02, 0x08023A02, 0x08023A05u);
      TIME(0x08023A04, 0x08023A04, 0x08023A07u, IW);
#endif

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
    TIME(0x08023A06, 0x08023A10, i + 1 < (s8)gUnknown_03005088 ? 0x08023931u : 0x08023A13u, IW);
  } while (++i < (s8)gUnknown_03005088);

  screenX -= gStageCamera.x;
  screenY -= gStageCamera.y;

  TIME(0x08023A12, 0x08023A34, time_off_across(screenX) ? 0x08023A4Bu : 0x08023A37u, IW, IW);
  TIME_RANGE(screenX, screenY, 0x08023A36, 0x08023A40, 0, 0x08023A42, 0x08023A48, 0, 0x08023A4Bu, 0x08023A59u);

  if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
    me->x = meX;
    TIME(0x08023A4A, 0x08023A56, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
  }
  TIME(0x08023A58, 0x08023A66, BACK);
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
