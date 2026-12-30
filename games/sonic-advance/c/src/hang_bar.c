// The hang bars: an invisible bar across a box that catches a falling player, carries them left or right as they hold
// the pad, and drops them when they jump or pass either end.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/hang_bar.c.
#include "core.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "hang_bar.h"

void PlayerSetHeight(struct StagePlayer *p, s32 height);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);

extern u8 gUnknown_03005088;
extern const s8 gUnknown_086C8CD8[];

#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)
#define BUTTON_JUMP gUnknown_030060E0[0]

// player directions on the pad
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20

// player flags and states
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
#define ITEM_EFFECT_HELD 0x80

#define CHARSTATE_SPIN 5
#define CHARSTATE_FALLING 18
#ifndef MATCHING
#define CHARACTER_AMY 3
#define CHARSTATE_AMY_THROWN 85
#endif
#define CHARSTATE_HANG_IDLE 35
#define CHARSTATE_HANG_MOVE 36

#define TILE_WIDTH 8
#define HANG_SPEED 0x200
#define HANG_CATCH_Y_OFFSET 18
#define HANG_RELEASE_Y_OFFSET 22

/** A hang bar's task: its entity, which characters it holds, and each character's world X in 256ths of a pixel. */
struct HangBar {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ u8 fillerC[0x30];
  /* 0x3C */ u8 heldFlags;
  /* 0x40 */ s32 playerX[2];
};

/** Task_HangBar, 0x0808BD40: updates any character hanging from the bar, releases them on jump or past its ends, and
 *  catches falling characters whose centre enters its box. */
void Task_HangBar(void) {
  struct HangBar *bar = TASK_DATA(gCurTask);
  s16 fromX = TO_WORLD_POS(bar->base.meX, bar->base.regionX);
  struct MapEntity *me = bar->base.me;
  s16 fromY = TO_WORLD_POS(me->y, bar->base.regionY);
  s32 i = 0;

  do {
    if (bar->heldFlags & (1 << i)) {
      if (PLAYER_AT(i).moveState & MOVESTATE_DEAD) {
        bar->heldFlags &= ~(1 << i);
        continue;
      }

      if (PLAYER_AT(i).unk38 & DPAD_RIGHT) {
        PLAYER_AT(i).unk40 = CHARSTATE_HANG_MOVE;
        PLAYER_AT(i).moveState &= ~MOVESTATE_FACING_LEFT;
        PLAYER_AT(i).x = bar->playerX[i] + HANG_SPEED;
      } else if (PLAYER_AT(i).unk38 & DPAD_LEFT) {
        PLAYER_AT(i).unk40 = CHARSTATE_HANG_MOVE;
        PLAYER_AT(i).moveState |= MOVESTATE_FACING_LEFT;
        PLAYER_AT(i).x = bar->playerX[i] - HANG_SPEED;
      } else {
        PLAYER_AT(i).unk40 = CHARSTATE_HANG_IDLE;
      }

      PLAYER_AT(i).y = (fromY + gUnknown_086C8CD8[PLAYER_AT(i).character]) << 8;
      bar->playerX[i] = PLAYER_AT(i).x;

      if ((PLAYER_AT(i).unk3A & BUTTON_JUMP)
          || ((fromX + (s8)me->d[0] * TILE_WIDTH) > (PLAYER_AT(i).x >> 8))
          || ((fromX + (s8)me->d[0] * TILE_WIDTH + me->d[2] * TILE_WIDTH) < (PLAYER_AT(i).x >> 8))) {
        Player_TransitionCancelFlyingAndBoost(PLAYER(i));
        PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
        PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
        PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
        PLAYER_AT(i).speedAirY = 0;
        PLAYER_AT(i).unk40 = CHARSTATE_SPIN;
        PLAYER_AT(i).y = (fromY + HANG_RELEASE_Y_OFFSET) << 8;
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
#ifndef MATCHING
        // with the bugs fixed he drops curled up, as his attack goes on, where the cartridge shows him falling
        // (hangbars.js)
        extern int sa_fixes_on(void);
        if (sa_fixes_on())
          PLAYER_AT(i).unk40 = PLAYER_AT(i).character == CHARACTER_AMY ? CHARSTATE_AMY_THROWN : CHARSTATE_SPIN;
        else
#endif
        PLAYER_AT(i).unk40 = CHARSTATE_FALLING;
        PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_HELD;

        if (PLAYER_AT(i).unk38 & DPAD_RIGHT) {
          PLAYER_AT(i).speedGroundX = HANG_SPEED;
          PLAYER_AT(i).speedAirX = HANG_SPEED;
        } else if (PLAYER_AT(i).unk38 & DPAD_LEFT) {
          PLAYER_AT(i).moveState |= MOVESTATE_FACING_LEFT;
          PLAYER_AT(i).speedGroundX = -HANG_SPEED;
          PLAYER_AT(i).speedAirX = -HANG_SPEED;
        } else {
          PLAYER_AT(i).speedGroundX = 0;
          PLAYER_AT(i).speedAirX = 0;
        }

        bar->heldFlags &= ~(1 << i);
      }
    } else {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && (PLAYER_AT(i).speedAirY > 0)) {
        s32 boxLeft = fromX + (s8)me->d[0] * TILE_WIDTH;
        if (boxLeft <= (PLAYER_AT(i).x >> 8) && (boxLeft + me->d[2] * TILE_WIDTH) >= (PLAYER_AT(i).x >> 8)) {
          s32 boxTop = fromY + (s8)me->d[1] * TILE_WIDTH;
          if (boxTop <= (PLAYER_AT(i).y >> 8) && (boxTop + me->d[3] * TILE_WIDTH) >= (PLAYER_AT(i).y >> 8)) {
            PLAYER_AT(i).unk14 = 0;
            Player_TransitionCancelFlyingAndBoost(PLAYER(i));
            PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
            PLAYER_AT(i).moveState &= ~MOVESTATE_IN_AIR;
            PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
            PLAYER_AT(i).itemEffect |= ITEM_EFFECT_HELD;

            if (PLAYER_AT(i).unk38 & DPAD_RIGHT) {
              PLAYER_AT(i).unk40 = CHARSTATE_HANG_MOVE;
              PLAYER_AT(i).moveState &= ~MOVESTATE_FACING_LEFT;
            } else if (PLAYER_AT(i).unk38 & DPAD_LEFT) {
              PLAYER_AT(i).unk40 = CHARSTATE_HANG_MOVE;
              PLAYER_AT(i).moveState |= MOVESTATE_FACING_LEFT;
            } else {
              PLAYER_AT(i).unk40 = CHARSTATE_HANG_IDLE;
            }

            PLAYER_AT(i).y = (fromY + HANG_CATCH_Y_OFFSET) << 8;
            bar->heldFlags |= (1 << i);
            bar->playerX[i] = PLAYER_AT(i).x;
            PlayerSetHeight(PLAYER(i), 14);
            PLAYER_AT(i).unkE = 6;
            PLAYER_AT(i).unkF = 14;
          }
        }
      }
    }
  } while (++i < gNumSingleplayerCharacters);

  if (!(bar->heldFlags & 0x3)) {
    fromX -= gStageCamera.x;
    fromY -= gStageCamera.y;
    if (IS_OUT_OF_CAM_RANGE(fromX, fromY)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, bar->base.meX);
      TaskDestroy(gCurTask);
    }
  }
}

/** CreateEntity_HangBar, 0x0808C450: the hang bar's task for its entity, holding nobody yet. */
void CreateEntity_HangBar(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_HangBar), sizeof(struct HangBar), 0x8000, 0, NULL);
  struct HangBar *bar = TASK_DATA(t);

  bar->base.regionX = regionX;
  bar->base.regionY = regionY;
  bar->base.me = me;
  bar->base.meX = me->x;
  bar->base.id = id;
  bar->heldFlags = 0;

  SET_MAP_ENTITY_INITIALIZED(me);
}
