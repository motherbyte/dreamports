// The spinning launcher: a place with nothing drawn that takes a character who comes to it, curled up, and turns
// them round and round it until they press the way out, then throws them that way.
#include "core.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "interactable_107.h"

/** The launcher's task: its entity, a sprite it never draws, which characters it holds, each a bit, its kind, and
 *  for the player and the partner each, the frames before it can take them again and where they are on their turn
 *  around it. */
struct Interactable107 {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 held;
  /* 0x3D */ u8 kind;
  /* 0x3E */ u8 wait[2];
  /* 0x40 */ u16 turn[2];
}; /* 0x44 */

// the sound of a character taken
#define SE_SPRING 170
// a player's state: in the air, curled up, dead, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
#define CHARSTATE_SPINATTACK 5
// the buttons pressed, of the + pad
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
#define DPAD_DOWN 0x80
// a whole turn of the sine table, and the frames the launcher leaves a character alone after throwing them
#define SIN_PERIOD 1024
#define ONE_CYCLE 1023
#define WAIT_AFTER_THROW 20

extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])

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

s32 Div(s32 num, s32 denom);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);

/** The character curled up, 6 pixels wide and 14 high from its middle. */
#define CURL_UP(p)            \
  {                           \
    PlayerSetHeight((p), 14); \
    (p)->unkE = 6;            \
    (p)->unkF = 14;           \
  }

/** CreateEntity_Interactable107, 0x080946C0: the launcher's task for its entity on the map, of the kind its first
 *  number says, holding nobody. */
void CreateEntity_Interactable107(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct Interactable107 *ia;
  s32 i;

  t = TaskCreate(CODE(Task_Interactable107), sizeof(struct Interactable107), 0x2000, 0, NULL);

  ia = TASK_DATA(t);

  ia->base.regionX = regionX;
  ia->base.regionY = regionY;
  ia->base.me = me;
  ia->base.meX = me->x;
  ia->base.id = id;

  ia->held = 0;
  ia->kind = me->d[0];

  i = 0;
  do {
    ia->wait[i] = 0;
    ia->turn[i] = 0;
  } while (++i < (s8)gUnknown_03005088);

  SET_MAP_ENTITY_INITIALIZED(me);
}

/** Task_Interactable107, 0x08094754: the launcher and each character alive. One that comes within 10 pixels of its
 *  entity is taken, still and curled up, with its sound. A character it holds turns around it, curled up in the air,
 *  4 pixels from its middle, until they press a way out its kind has: right or down for the first kind, which holds
 *  them 4 pixels higher, right, a little down too, or left for the second, right for the third, down for the fourth.
 *  Then they're thrown from its middle that way, 9 pixels a frame for most, and left alone for 20 frames. It goes
 *  once it's off the screen holding nobody. */
void Task_Interactable107(void) {
  struct Interactable107 *ia = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  s16 screenX, screenY;
  s16 throwX;
  s16 throwY;
  s32 raised;
  struct MapEntity *me = ia->base.me;
  s32 i;

  worldX = TO_WORLD_POS(ia->base.meX, ia->base.regionX);
  worldY = TO_WORLD_POS(me->y, ia->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;

  i = 0;
  do {
    throwX = 0;
    throwY = 0;

    if (PLAYER_AT(i).moveState & MOVESTATE_DEAD) {
      continue;
    }

    if (GET_BIT(ia->held, i)) {
      if (ia->kind == 0) {
        raised = 4;

        if (PLAYER_AT(i).unk3A & DPAD_RIGHT) {
          throwX = 0x900;
        } else if (PLAYER_AT(i).unk3A & DPAD_DOWN) {
          throwY = 0x900;
        }
      } else if (ia->kind == 1) {
        raised = 0;

        if (PLAYER_AT(i).unk3A & DPAD_RIGHT) {
          throwX = 0x700;
          throwY = 0x800;
        } else if (PLAYER_AT(i).unk3A & DPAD_LEFT) {
          throwX = -0x900;
          throwY = 0x700;
        }
      } else if (ia->kind == 2) {
        raised = 0;

        if (PLAYER_AT(i).unk3A & DPAD_RIGHT) {
          throwX = 0x900;
        }
      } else if (ia->kind == 3) {
        raised = 0;

        if (PLAYER_AT(i).unk3A & DPAD_DOWN) {
          throwY = 0x900;
        }
      }

      ia->turn[i] += 4;

      if (ia->turn[i] > SIN_PERIOD) {
        s32 back = -SIN_PERIOD;
        ia->turn[i] += back;
      }

      PLAYER_AT(i).x = (worldX << 8) + Div(COS((ia->turn[i] * 8) & ONE_CYCLE), 16);
      PLAYER_AT(i).y = ((worldY - raised) << 8) + Div(SIN((ia->turn[i] * 8) & ONE_CYCLE), 16);

      Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
      PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
      CURL_UP(&PLAYER_AT(i));
      PLAYER_AT(i).moveState |= MOVESTATE_4;
      PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
      PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;

      if (throwX != 0 || throwY != 0) {
        PLAYER_AT(i).x = worldX << 8;
        PLAYER_AT(i).y = worldY << 8;

        ia->wait[i] = WAIT_AFTER_THROW;
        CLEAR_BIT(ia->held, i);

        PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
        PLAYER_AT(i).unk14 = 0;
        PLAYER_AT(i).speedAirY = throwY;
        PLAYER_AT(i).speedAirX = throwX;
        PLAYER_AT(i).speedGroundX = throwX;
      }
    } else if (ia->wait[i] > 0) {
      ia->wait[i]--;
    } else {
      if (((worldX - 10 <= (PLAYER_AT(i).x >> 8)) && (worldX + 10 >= (PLAYER_AT(i).x >> 8)))
          && ((worldY - 10 <= (PLAYER_AT(i).y >> 8)) && (worldY + 10 >= (PLAYER_AT(i).y >> 8)))) {
        PLAYER_AT(i).moveState |= MOVESTATE_4;
        PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;

        ia->turn[i] = 0;
        PLAYER_AT(i).x = worldX << 8;
        PLAYER_AT(i).y = worldY << 8;

        PLAYER_AT(i).speedAirY = 0;
        PLAYER_AT(i).speedAirX = 0;
        PLAYER_AT(i).speedGroundX = 0;

        CURL_UP(&PLAYER_AT(i));

        m4aSongNumStart(SE_SPRING);

        SET_BIT(ia->held, i);
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if ((ia->held & 0x3) == 0) {
    if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, ia->base.meX);
      TaskDestroy(gCurTask);
      return;
    }
  }
}
