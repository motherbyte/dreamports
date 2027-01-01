// Two players of a multiplayer game against each other: whether this console's player is hit by another console's, or
// hits it, and how the two push, carry and stop one another.
#include "stage_init.h"
#include "multiplayer.h"
#include "time_memcpy.h"
#include "time_calls.h"
#include "time_multiplayer_collision.h"

// what a test gives back
#define HIT_BY_ATTACK 0x00000001
#define HIT_THE_OTHER 0x00000002
#define HIT_FROM_ABOVE 0x00010000
#define HIT_FROM_LEFT 0x00020000
#define HIT_FROM_RIGHT 0x00040000
#define HIT_FROM_BELOW 0x00100000
#define HIT_FAST 0x00200000

// a player's moveState, whose bits for standing on something, for 0x20 and for the way faced a test gives back too
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_20 0x20
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_4000000 0x4000000

#define CHARSTATE_WALK 4
#define CHARSTATE_14 14

#define SE_PUSHED 161
#define SE_BUMPED 162

#define STAGE_FLAG_GRAVITY_INVERTED 0x80

// faster than this, a player running into another throws them
#define THROW_SPEED 0x480

#define ABS(value) ((value) >= 0 ? (value) : -(value))

s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32));
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer);
s32 sub_803FC64(s32 x, s32 y, s32 layer);
void PlayerSetHeight(struct StagePlayer *p, s32 height);
void PlayerLand(struct StagePlayer *p);
bool32 sa2__sub_800DE44(struct StagePlayer *p);

// a player's sprite has two boxes: the one it's hit in, and the one it attacks with
#define BOX(sprite, n) (((struct PlayerSprite2 *)(sprite))->hitboxes[n])

// two boxes touching, each by its corner's place and its sides from there
#define BOXES_TOUCH_ALONG(at0, near0, far0, at1, near1, far1)                                                         \
  (((at0) + (near0) <= (at1) + (near1) && (at0) + (near0) + ((far0) - (near0)) >= (at1) + (near1))                   \
   || ((at0) + (near0) >= (at1) + (near1) && (at1) + (near1) + ((far1) - (near1)) >= (at0) + (near0)))
#define BOXES_TOUCH(x0, y0, box0, x1, y1, box1)                                                                       \
  (BOXES_TOUCH_ALONG(x0, (box0).left, (box0).right, x1, (box1).left, (box1).right)                                   \
   && BOXES_TOUCH_ALONG(y0, (box0).top, (box0).bottom, y1, (box1).top, (box1).bottom))
// the same with each box's sides in an array: left, top, right and bottom
#define SIDES_TOUCH(x0, y0, sides0, x1, y1, sides1)                                                                   \
  (BOXES_TOUCH_ALONG(x0, (sides0)[0], (sides0)[2], x1, (sides1)[0], (sides1)[2])                                     \
   && BOXES_TOUCH_ALONG(y0, (sides0)[1], (sides0)[3], y1, (sides1)[1], (sides1)[3]))

// on the ground again, but for Knuckles as he glides or climbs, and Amy in her hammer's dive
#define LEAVE_AIR(p)                                                                                                  \
  if (!((p)->character == 2 && ((s8)(p)->unk3D == 1 || (s8)(p)->unk3D == 3))                                          \
      && !((p)->character == 3 && ((p)->moveState & MOVESTATE_4000000) && (s8)(p)->unk3E != 0)) {                     \
    gStagePlayer.moveState &= ~MOVESTATE_IN_AIR;                                                                      \
  }

// stage_init.h's STAND_UP as a loop of one turn, past which the original's compiler doesn't reuse the zeros it has
#define STAND_UP_ONCE(p) do STAND_UP(p) while (0)

// (for the console's time: whether the player leaves the air, and has only now landed on the other)
#define HEAD_TIME                                                                                                     \
  (TIME_IF(SOLID_HEAD_PUSHED, res < 0) | TIME_IF(SOLID_HEAD_FLIER, gStagePlayer.character == 2)                       \
   | TIME_IF(SOLID_HEAD_GLIDES, (s8)gStagePlayer.unk3D == 1) | TIME_IF(SOLID_HEAD_CLIMBS, (s8)gStagePlayer.unk3D == 3) \
   | TIME_IF(SOLID_HEAD_AMY, gStagePlayer.character == 3)                                                            \
   | TIME_IF(SOLID_HEAD_DIVES, gStagePlayer.moveState & MOVESTATE_4000000)                                           \
   | TIME_IF(SOLID_HEAD_HAMMER, (s8)gStagePlayer.unk3E != 0) | TIME_IF(SOLID_HEAD_FRESH, !stood))

/** sa2__sub_800D0A0, 0x080097E4 to 0x0800A392: this console's player against another console's, at x, y and with
 *  their speed, as something solid: one lands on the other's head, bumps their own on the other's feet, or is stopped
 *  or thrown by their side. Gives back which it was. */
u32 sa2__sub_800D0A0(struct Sprite *s, s16 x, s16 y, s16 qSpeedX, s16 qSpeedY, u8 layer, u8 throws) {
  s8 ownSide[4] = {-(gStagePlayer.unkE + 5), 1 - gStagePlayer.unkF, gStagePlayer.unkE + 5, gStagePlayer.unkF - 1};
  s8 own[4] = {-gStagePlayer.unkE, -gStagePlayer.unkF, gStagePlayer.unkE, gStagePlayer.unkF};
  u32 result = 0;
  bool32 stood = FALSE;
  s32 px, py;
  u16 gravity = gStageFlags & STAGE_FLAG_GRAVITY_INVERTED;
  struct MpPlayer *mpp = TASK_DATA(gCurTask);
  s8 otherSide[4] = {-(gStagePlayer.unkE + 5), 1 - mpp->unk58[0], gStagePlayer.unkE + 5, mpp->unk58[0] - 1};
  s8 other[4] = {-gStagePlayer.unkE, -mpp->unk58[0], gStagePlayer.unkE, mpp->unk58[0]};
  s32 res;
#ifndef MATCHING
  u32 at = 0x080097E4;

  for (res = 0; res < 4; res++) {
    TIME_WALK(solidRuns, at, 0);
    TIME_MEMCPY(IW, IW, 4);
  }
  TIME_WALK(solidRuns, at,
            TIME_IF(SOLID_NO_BOX, s->hitboxes[0].index == -1) | TIME_IF(SOLID_DEAD, gStagePlayer.moveState & MOVESTATE_DEAD)
                | TIME_IF(SOLID_OFF_ACROSS, x != gStagePlayer.x >> 8) | TIME_IF(SOLID_OFF_DOWN, y != gStagePlayer.y >> 8)
                | TIME_IF(SOLID_SAME_LAYER, layer == gStagePlayer.unk27)
                | TIME_IF(SOLID_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)
                | TIME_IF(SOLID_ON_THIS, gStagePlayer.unk28 == (u32)s));
  TIME_WALK(solidEndRuns, at, 0);
#endif

  if (s->hitboxes[0].index == -1 || (gStagePlayer.moveState & MOVESTATE_DEAD)
      || (x == gStagePlayer.x >> 8 && y == gStagePlayer.y >> 8)) {
    return 0;
  }

  px = gStagePlayer.x;
  py = gStagePlayer.y;
  if (layer != gStagePlayer.unk27) return result;

  if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
    gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    stood = TRUE;
  }

#ifndef MATCHING
  {
    u32 ways = TIME_IF(SOLID_UNDER_INVERTED, gravity) | TIME_IF(SOLID_UNDER_LOWER, py >> 8 > y)
        | TIME_IF(SOLID_UNDER_RISING, gStagePlayer.speedAirY - qSpeedY < 0)
        | TIME_IF(SOLID_UNDER_SINKING, gStagePlayer.speedAirY + qSpeedY < 0);

    TIME_WALK(solidRuns, at,
              TIME_ALONG(SOLID_ACROSS, x, other[0], other[2], px >> 8, own[0], own[2])
                  | TIME_ALONG(SOLID_DOWN, y, other[1], other[3], py >> 8, own[1], own[3]) | TIME_IF(SOLID_INVERTED, gravity)
                  | TIME_IF(SOLID_LOWER, py >> 8 > y) | TIME_IF(SOLID_FALLING, gStagePlayer.speedAirY - qSpeedY >= 0)
                  | TIME_IF(SOLID_RISING, gStagePlayer.speedAirY + qSpeedY >= 0));
    TIME_WALK(solidUnderRuns, at, ways);
  }
#endif
  if (y != py >> 8 && SIDES_TOUCH(x, y, other, px >> 8, py >> 8, own)) {
    if ((!gravity && py >> 8 <= y && gStagePlayer.speedAirY - qSpeedY >= 0)
        || (gravity && py >> 8 > y && gStagePlayer.speedAirY + qSpeedY >= 0)) {
      // on the other's head
      if (!gravity) {
        py += ((y + other[1] - own[3]) << 8) - (gStagePlayer.y & ~0xFF);
        TIME_WALK(solidHeadRuns, at, 0);
        res = sa2__sub_801F100((py >> 8) - gStagePlayer.unkF, px >> 8, layer, -8, CODE(sa2__sub_801EC3C));
        TIME_WALK(solidHeadRuns, at, HEAD_TIME);
        if (res < 0) {
          gStagePlayer.moveState &= ~MOVESTATE_SPIN_ATTACK;
          LEAVE_AIR(&gStagePlayer);
          STAND_UP_ONCE(&gStagePlayer);
          gStagePlayer.speedAirY = 0;
          gStagePlayer.y -= res << 8;
          TIME_WALK(solidHeadRuns, at, 0);
        } else {
          result |= MOVESTATE_STOOD_ON_OBJ;
          gStagePlayer.moveState |= MOVESTATE_STOOD_ON_OBJ;
          LEAVE_AIR(&gStagePlayer);
          gStagePlayer.unk28 = (u32)s;
          gStagePlayer.speedAirY = 0;
          gStagePlayer.y = py;
          if (!stood) {
            PlayerLand(&gStagePlayer);
            gStagePlayer.speedGroundX = gStagePlayer.speedAirX;
            gStagePlayer.unk14 = 0;
          }
        }
      } else {
        py += ((y + other[3] + own[3]) << 8) - (gStagePlayer.y & ~0xFF);
        res = sa2__sub_801F100((py >> 8) + gStagePlayer.unkF, px >> 8, layer, 8, CODE(sa2__sub_801EC3C));
        if (res < 0) {
          gStagePlayer.moveState &= ~MOVESTATE_SPIN_ATTACK;
          LEAVE_AIR(&gStagePlayer);
          STAND_UP_ONCE(&gStagePlayer);
          gStagePlayer.speedAirY = 0;
          gStagePlayer.y += res << 8;
        } else {
          result |= MOVESTATE_STOOD_ON_OBJ;
          gStagePlayer.moveState |= MOVESTATE_STOOD_ON_OBJ;
          LEAVE_AIR(&gStagePlayer);
          gStagePlayer.unk28 = (u32)s;
          gStagePlayer.speedAirY = 0;
          gStagePlayer.y = py;
          if (!stood) {
            PlayerLand(&gStagePlayer);
            gStagePlayer.speedGroundX = gStagePlayer.speedAirX;
            gStagePlayer.unk14 = 0;
          }
        }
      }
      goto done;
    } else if ((!gravity && py >> 8 > y && gStagePlayer.speedAirY - qSpeedY < 0)
               || (gravity && py >> 8 <= y && gStagePlayer.speedAirY + qSpeedY < 0)) {
      // from under the other
      if (!gravity) {
        res = sa2__sub_801F100((py >> 8) + gStagePlayer.unkF, px >> 8, layer, 8, CODE(sa2__sub_801EC3C));
        if (res < 0) {
          gStagePlayer.moveState &= ~MOVESTATE_SPIN_ATTACK;
          LEAVE_AIR(&gStagePlayer);
          STAND_UP_ONCE(&gStagePlayer);
          gStagePlayer.speedAirY = 0;
          gStagePlayer.y += res << 8;
        } else {
          gStagePlayer.x = px;
          gStagePlayer.y = py;
        }
        if (gStagePlayer.speedAirY - qSpeedY <= 0) {
          result |= HIT_FROM_ABOVE;
          goto done;
        }
      } else {
        res = sa2__sub_801F100((py >> 8) - gStagePlayer.unkF, px >> 8, layer, -8, CODE(sa2__sub_801EC3C));
        if (res < 0) {
          gStagePlayer.moveState &= ~MOVESTATE_SPIN_ATTACK;
          LEAVE_AIR(&gStagePlayer);
          STAND_UP_ONCE(&gStagePlayer);
          gStagePlayer.speedAirY = 0;
          gStagePlayer.y -= res << 8;
        } else {
          gStagePlayer.x = px;
          gStagePlayer.y = py;
        }
        if (gStagePlayer.speedAirY + qSpeedY <= 0) {
          result |= HIT_FROM_ABOVE;
          goto done;
        }
      }
    }
  }

  TIME_WALK_TO(0x0800A372, solidSideRuns, at,
               TIME_IF(SOLID_SIDE_STEEP, (((gStagePlayer.unk14 + 0x20) & 0xC0) >> 6) & 1)
                   | TIME_ALONG(SOLID_SIDE_ACROSS, x, otherSide[0], otherSide[2], px >> 8, ownSide[0], ownSide[2])
                   | TIME_ALONG(SOLID_SIDE_DOWN, y, otherSide[1], otherSide[3], py >> 8, ownSide[1], ownSide[3])
                   | TIME_IF(SOLID_SIDE_TO_RIGHT, px >> 8 <= x));
  // on a slope steeper than that the sides don't count
  if (!((((gStagePlayer.unk14 + 0x20) & 0xC0) >> 6) & 1)
      && SIDES_TOUCH(x, y, otherSide, px >> 8, py >> 8, ownSide)) {
    if (px >> 8 <= x) {
      if (!(gStagePlayer.moveState & MOVESTATE_FACING_LEFT)) {
        // running right into the other
        result |= HIT_FROM_RIGHT;
        if ((s8)gStagePlayer.unk3E != 0) {
          gStagePlayer.speedAirX = 0;
        } else {
          px = (x + otherSide[0] - ownSide[2]) << 8;
          if (ABS(gStagePlayer.speedAirX) > THROW_SPEED) {
            result |= HIT_FAST;
            if (qSpeedX > 0) {
              if (throws) {
                gStagePlayer.speedGroundX = qSpeedX;
                gStagePlayer.speedAirX = qSpeedX;
                STAND_UP_ONCE(&gStagePlayer);
                gStagePlayer.unk40 = CHARSTATE_WALK;
                gStagePlayer.unk3D = 0;
                gStagePlayer.unk3E = 0;
                m4aSongNumStart(SE_PUSHED);
              } else {
                gStagePlayer.speedGroundX = qSpeedX;
                gStagePlayer.speedAirX = qSpeedX;
                gStagePlayer.x += 0x100;
                m4aSongNumStart(SE_BUMPED);
              }
            } else {
              gStagePlayer.moveState |= MOVESTATE_IN_AIR;
              gStagePlayer.speedAirX = -0x180;
              gStagePlayer.speedAirY = -0x300;
            }
          } else if (gStagePlayer.speedAirX != 0) {
            res = sa2__sub_801F100(px >> 8, (py >> 8) - gStagePlayer.unkE, layer, -8, CODE(sub_803FC64));
            if (res < 0) {
              gStagePlayer.moveState &= ~MOVESTATE_SPIN_ATTACK;
              LEAVE_AIR(&gStagePlayer);
              STAND_UP_ONCE(&gStagePlayer);
              gStagePlayer.speedAirX = 0;
              gStagePlayer.x -= res << 8;
            } else {
              if (!(gStagePlayer.moveState & MOVESTATE_IN_AIR)) {
                gStagePlayer.moveState |= MOVESTATE_20;
                result |= MOVESTATE_20;
                gStagePlayer.moveState &= ~MOVESTATE_SPIN_ATTACK;
                result &= ~MOVESTATE_SPIN_ATTACK;
                STAND_UP_ONCE(&gStagePlayer);
                gStagePlayer.unk40 = CHARSTATE_14;
              }
              gStagePlayer.moveState &= ~MOVESTATE_FACING_LEFT;
              result &= ~MOVESTATE_FACING_LEFT;
              gStagePlayer.speedGroundX = 0;
              gStagePlayer.speedAirX = 0;
              gStagePlayer.x = px;
              gStagePlayer.y = py;
            }
          }
        }
      } else {
        // the other runs into this player's back
        result |= HIT_FROM_RIGHT;
        if ((s8)gStagePlayer.unk3E != 0) {
          gStagePlayer.speedAirX = 0;
        } else if (ABS(qSpeedX) > THROW_SPEED) {
          result |= HIT_FAST;
          if (qSpeedX < 0) {
            if (throws) {
              gStagePlayer.speedGroundX = qSpeedX;
              gStagePlayer.speedAirX = qSpeedX;
              STAND_UP_ONCE(&gStagePlayer);
              gStagePlayer.unk40 = CHARSTATE_WALK;
              gStagePlayer.unk3D = 0;
              gStagePlayer.unk3E = 0;
              m4aSongNumStart(SE_PUSHED);
            } else {
              sa2__sub_800DE44(&gStagePlayer);
              m4aSongNumStart(SE_BUMPED);
            }
          } else {
            gStagePlayer.speedGroundX = 0;
            gStagePlayer.speedAirX = 0;
          }
        }
      }
    } else {
      if (gStagePlayer.moveState & MOVESTATE_FACING_LEFT) {
        // running left into the other
        result |= HIT_FROM_LEFT;
        if ((s8)gStagePlayer.unk3E != 0) {
          gStagePlayer.speedAirX = 0;
        } else {
          px = (x + otherSide[2] - ownSide[0]) << 8;
          if (ABS(gStagePlayer.speedAirX) > THROW_SPEED) {
            result |= HIT_FAST;
            if (qSpeedX < 0) {
              if (throws) {
                gStagePlayer.speedGroundX = qSpeedX;
                gStagePlayer.speedAirX = qSpeedX;
                STAND_UP_ONCE(&gStagePlayer);
                gStagePlayer.unk40 = CHARSTATE_WALK;
                gStagePlayer.unk3D = 0;
                gStagePlayer.unk3E = 0;
                m4aSongNumStart(SE_PUSHED);
              } else {
                gStagePlayer.speedGroundX = qSpeedX;
                gStagePlayer.speedAirX = qSpeedX;
                gStagePlayer.x -= 0x100;
                m4aSongNumStart(SE_BUMPED);
              }
            } else {
              gStagePlayer.moveState |= MOVESTATE_IN_AIR;
              gStagePlayer.speedAirX = 0x180;
              gStagePlayer.speedAirY = -0x300;
            }
          } else if (gStagePlayer.speedAirX != 0) {
            res = sa2__sub_801F100(px >> 8, (py >> 8) + gStagePlayer.unkE, layer, 8, CODE(sub_803FC64));
            if (res < 0) {
              gStagePlayer.moveState &= ~MOVESTATE_SPIN_ATTACK;
              LEAVE_AIR(&gStagePlayer);
              STAND_UP_ONCE(&gStagePlayer);
              gStagePlayer.speedAirX = 0;
              gStagePlayer.x += res << 8;
            } else {
              if (!(gStagePlayer.moveState & MOVESTATE_IN_AIR)) {
                gStagePlayer.moveState |= MOVESTATE_20;
                result |= MOVESTATE_20;
                gStagePlayer.moveState &= ~MOVESTATE_SPIN_ATTACK;
                result &= ~MOVESTATE_SPIN_ATTACK;
                gStagePlayer.unk40 = CHARSTATE_14;
                STAND_UP_ONCE(&gStagePlayer);
              }
              gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
              result |= MOVESTATE_FACING_LEFT;
              gStagePlayer.speedGroundX = 0;
              gStagePlayer.speedAirX = 0;
              gStagePlayer.x = px + 0x100;
              gStagePlayer.y = py;
            }
          }
        }
      } else {
        // the other runs into this player's back; the original puts which side in moveState, not in what it gives back
        gStagePlayer.moveState |= HIT_FROM_LEFT;
        if ((s8)gStagePlayer.unk3E != 0) {
          gStagePlayer.speedAirX = 0;
        } else if (ABS(qSpeedX) > THROW_SPEED) {
          result |= HIT_FAST;
          if (qSpeedX > 0) {
            if (throws) {
              gStagePlayer.speedGroundX = qSpeedX;
              gStagePlayer.speedAirX = qSpeedX;
              STAND_UP_ONCE(&gStagePlayer);
              gStagePlayer.unk40 = CHARSTATE_WALK;
              gStagePlayer.unk3D = 0;
              gStagePlayer.unk3E = 0;
              m4aSongNumStart(SE_PUSHED);
            } else {
              sa2__sub_800DE44(&gStagePlayer);
              m4aSongNumStart(SE_BUMPED);
            }
          } else {
            gStagePlayer.speedGroundX = 0;
            gStagePlayer.speedAirX = 0;
          }
        }
      }
    }
  }

done:
#ifndef MATCHING
  // (the ways the two push each other aren't told)
  if (at != 0x0800A378) at = 0x0800A372;
#endif
  TIME_WALK(solidEndRuns, at,
            TIME_IF(SOLID_END_STOOD, stood) | TIME_IF(SOLID_END_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ));
  if (stood && !(gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)) {
    gStagePlayer.moveState &= ~MOVESTATE_20;
    gStagePlayer.moveState |= MOVESTATE_IN_AIR;
  }
  return result;
}

#ifdef MATCHING
// numbers the original's compiler had given out by then, from which it orders what it keeps on the stack
#define EIGHT(name) name##0, name##1, name##2, name##3, name##4, name##5, name##6, name##7
#define COMPILER_NUMBERS() s32 EIGHT(a), EIGHT(b), EIGHT(c), EIGHT(d), EIGHT(e), EIGHT(f), EIGHT(g), EIGHT(h)
#endif

/** sa2__sub_800DA4C, 0x0800A3A8: whether another console's player, at x, y, and this console's touch with an attack:
 *  the box a player attacks with is its second. Gives back which of the two hit the other, and from which side. */
u32 sa2__sub_800DA4C(struct Sprite *s, s16 x, s16 y, s32 speedX, s32 speedY, u8 layer) {
#ifdef MATCHING
  COMPILER_NUMBERS();
#endif
  struct Sprite *own;
  struct MpPlayer *mpp;
  u32 result = 0;
  struct StagePlayer *p = &gStagePlayer;
#ifndef MATCHING
  u32 at = 0x0800A3A8;

  mpp = TASK_DATA(gMultiplayerPlayerTasks[SIO_ID()]);
  own = &mpp->s;
  TIME_WALK(attackRuns, at,
            TIME_IF(ATTACK_DEAD, p->moveState & MOVESTATE_DEAD) | TIME_IF(ATTACK_SAME_LAYER, layer == p->unk27)
                | TIME_IF(ATTACK_MOVES_ACROSS, p->speedAirX != 0 || p->speedAirY != 0)
                | TIME_IF(ATTACK_NO_ATTACK, BOX(s, 1).index == -1)
                | TIME_ALONG(ATTACK_HIT_ACROSS, x, BOX(s, 1).left, BOX(s, 1).right, mpp->x, BOX(own, 0).left, BOX(own, 0).right)
                | TIME_ALONG(ATTACK_HIT_DOWN, y, BOX(s, 1).top, BOX(s, 1).bottom, mpp->y, BOX(own, 0).top, BOX(own, 0).bottom)
                | TIME_IF(ATTACK_OWN_ATTACK, BOX(own, 1).index != -1) | TIME_IF(ATTACK_BOX, BOX(s, 0).index != -1)
                | TIME_ALONG(ATTACK_ACROSS, x, BOX(s, 0).left, BOX(s, 0).right, mpp->x, BOX(own, 1).left, BOX(own, 1).right)
                | TIME_ALONG(ATTACK_DOWN, y, BOX(s, 0).top, BOX(s, 0).bottom, mpp->y, BOX(own, 1).top, BOX(own, 1).bottom)
                | TIME_IF(ATTACK_FROM_RIGHT, mpp->x > x) | TIME_IF(ATTACK_FROM_ABOVE, mpp->y > y)
                | TIME_IF(ATTACK_NO_OWN_BOX, BOX(own, 0).index == -1));
#endif

  if (p->moveState & MOVESTATE_DEAD) return 0;

  mpp = TASK_DATA(gMultiplayerPlayerTasks[SIO_ID()]);
  own = &mpp->s;

  if (layer != p->unk27) return 0;

  // standing still, this player can be hit by the other's attack
  if (p->speedAirX == 0 && p->speedAirY == 0 && BOX(s, 1).index != -1) {
    if (BOXES_TOUCH(x, y, BOX(s, 1), mpp->x, mpp->y, BOX(own, 0))) result |= HIT_THE_OTHER;
  }

  if (BOX(own, 1).index != -1 && BOX(s, 0).index != -1
      && BOXES_TOUCH(x, y, BOX(s, 0), mpp->x, mpp->y, BOX(own, 1))) {
    if (mpp->x > x) {
      result |= HIT_FROM_RIGHT;
    } else {
      result |= HIT_FROM_LEFT;
    }

    if (mpp->y > y) {
      result |= HIT_FROM_ABOVE;
    } else {
      result |= HIT_FROM_BELOW;
    }

    result |= HIT_BY_ATTACK;
  } else if (BOX(own, 0).index != -1 && BOX(s, 1).index != -1
             && BOXES_TOUCH(x, y, BOX(s, 1), mpp->x, mpp->y, BOX(own, 0))) {
    result |= HIT_THE_OTHER;
  }

  return result;
}
