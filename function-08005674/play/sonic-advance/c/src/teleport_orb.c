// The teleport orb: a spot in the stage that takes a character touching it somewhere else in the stage, curled up and
// held still while the camera travels there, and lets them go once the camera has stopped with them on the screen.
#include "core.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "teleport_orb.h"

void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);

// the sound of a spring
#define SE_SPRING 170
// a player's state: in the air, curled up, dead, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
// the pose of a character curled up
#define CHARSTATE_SPIN_ATTACK 5
// the first player
#define PLAYER_1 0
// how far from the orb's middle a character touches it, in pixels
#define ORB_REACH 12
// the screen's size and its middle, in pixels
#define DISPLAY_WIDTH 240
#define DISPLAY_HEIGHT 160
#define DISPLAY_CENTER_X 120
#define DISPLAY_CENTER_Y 80

/** The orb's task: its entity, where it takes a character, in steps of 256 pixels, each held times 256, where the
 *  camera was a frame ago, which characters it is taking, a bit each, and how much further it takes them, in 256ths
 *  of a pixel. */
struct TeleportOrb {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ u8 unused[0x30];
  /* 0x3C */ u16 destX;
  /* 0x3E */ u16 destY;
  /* 0x40 */ s16 cameraX;
  /* 0x42 */ s16 cameraY;
  /* 0x44 */ s16 taking;
  /* 0x46 */ u16 qDestX;
  /* 0x48 */ u16 qDestY;
};

/** The character `p` held by the orb, which nothing else can then take: its byte taken as a whole number, the held
 *  bit set in it, and written back, as the original's code does. */
#define HOLD(p)                    \
  {                                \
    u32 effect = (p).itemEffect;   \
    effect |= ITEM_EFFECT_HELD;    \
    (p).itemEffect = effect;       \
  }

/** CreateEntity_TeleportOrb, 0x0808462C: the orb's task for its entity, taking characters to the place its four
 *  numbers give, 256 pixels and then a pixel a step each way. */
void CreateEntity_TeleportOrb(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_TeleportOrb), sizeof(struct TeleportOrb), 0x2000, 0, NULL);
  struct TeleportOrb *orb = TASK_DATA(t);

  orb->base.regionX = regionX;
  orb->base.regionY = regionY;
  orb->base.me = me;
  orb->base.meX = me->x;
  orb->base.id = id;

  orb->destX = (s8)me->d[0] << 8;
  orb->destY = (s8)me->d[1] << 8;
  orb->qDestX = me->d[2] << 8;
  orb->qDestY = me->d[3] << 8;

  orb->cameraX = 0;
  orb->cameraY = 0;
  orb->taking = 0;

  SET_MAP_ENTITY_INITIALIZED(me);
}

/** Task_TeleportOrb, 0x080846D8: each character alive touching the orb stops flying or boosting and is taken to its
 *  place, curled up, still and held, with a spring's sound. Each one being taken stays so while the camera moves or
 *  they are off the screen, and is let go, falling, once it has stopped with them on it. One that dies is let go,
 *  and the first player is put in the middle of the screen. With nobody taken, off the screen it goes. */
void Task_TeleportOrb(void) {
  struct TeleportOrb *orb = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  s16 screenX, screenY;
  struct MapEntity *me;
  s32 i;

  me = orb->base.me;

  worldX = TO_WORLD_POS(orb->base.meX, orb->base.regionX);
  worldY = TO_WORLD_POS(me->y, orb->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;

  i = 0;
  do {
    if ((orb->taking >> i) & 1) {
      if ((gStageCamera.x == orb->cameraX && gStageCamera.y == orb->cameraY)
          && (gStageCamera.x <= (PLAYER_AT(i).x >> 8)) && (gStageCamera.x + DISPLAY_WIDTH >= (PLAYER_AT(i).x >> 8))
          && (gStageCamera.y <= (PLAYER_AT(i).y >> 8)) && (gStageCamera.y + DISPLAY_HEIGHT >= (PLAYER_AT(i).y >> 8))) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        orb->taking &= ~(1 << i);
        PLAYER_AT(i).speedAirY = 0;
        PLAYER_AT(i).speedAirX = 0;
        PLAYER_AT(i).speedGroundX = 0;
        PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_HELD;
      } else {
        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
        PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
        PLAYER_AT(i).speedAirY = 0;
        PLAYER_AT(i).speedAirX = 0;
        PLAYER_AT(i).speedGroundX = 0;
        PLAYER_AT(i).unk40 = CHARSTATE_SPIN_ATTACK;

        STAND_UP(&PLAYER_AT(i));
        orb->taking |= 1 << i;
      }

      if (PLAYER_AT(i).moveState & MOVESTATE_DEAD) {
        orb->taking &= ~(1 << i);
        PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;

        if (PLAYER_AT(i).playerId == PLAYER_1) {
          PLAYER_AT(i).y = (gStageCamera.y + DISPLAY_CENTER_Y) << 8;
          PLAYER_AT(i).x = (gStageCamera.x + DISPLAY_CENTER_X) << 8;
          gStageCamera.shiftY = 0;
          gStageCamera.shiftX = 0;
        }
      }

      orb->cameraX = gStageCamera.x;
      orb->cameraY = gStageCamera.y;
    } else {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
        if ((worldX - ORB_REACH <= (PLAYER_AT(i).x >> 8)) && (worldX + ORB_REACH >= (PLAYER_AT(i).x >> 8))
            && (worldY - ORB_REACH <= (PLAYER_AT(i).y >> 8)) && (worldY + ORB_REACH >= (PLAYER_AT(i).y >> 8))) {
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
          PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;

          PLAYER_AT(i).x = (orb->destX << 8) + orb->qDestX;
          PLAYER_AT(i).y = (orb->destY << 8) + orb->qDestY;
          PLAYER_AT(i).speedAirY = 0;
          PLAYER_AT(i).speedAirX = 0;
          PLAYER_AT(i).speedGroundX = 0;
          PLAYER_AT(i).unk40 = CHARSTATE_SPIN_ATTACK;

          STAND_UP(&PLAYER_AT(i));

          m4aSongNumStart(SE_SPRING);
          orb->taking |= 1 << i;
          if (i != 0) {
            HOLD(gStagePartner);
          } else {
            HOLD(gStagePlayer);
          }

          orb->cameraX = gStageCamera.x;
          orb->cameraY = gStageCamera.y;
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (!(orb->taking & 0x3)) {
    if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, orb->base.meX);
      TaskDestroy(gCurTask);
      return;
    }
  }
}
