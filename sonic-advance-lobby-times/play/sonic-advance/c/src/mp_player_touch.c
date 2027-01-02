// A linked player's touches: this console's player hangs from a Tails who flies, rides on a Knuckles who glides, stands on
// the others, and is launched by an Amy's hammer.
#include "core.h"
#include "mp_player.h"
#include "stage_init.h"
#include "time_memcpy.h"
#include "time_mp_player_touch.h"
#include "time_told.h"

#define CHARSTATE_IDLE 0
#define CHARSTATE_SPRING_B 21
#define CHARSTATE_38 38
#define CHARSTATE_AMY_SA1_JUMP 42
#define SE_SPRING 170
#define SPRITE_FLAG_ANIM_OVER 0x4000
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define ANIMS_PER_CHARACTER 99
#define CHARACTER_TAILS 1
#define CHARACTER_KNUCKLES 2
#define NOT_FLYING(s)                                                                                                  \
  ((s)->graphics.anim != CHARACTER_TAILS * ANIMS_PER_CHARACTER + 58 &&                                                 \
   (s)->graphics.anim != CHARACTER_TAILS * ANIMS_PER_CHARACTER + 57 &&                                                 \
   (s)->graphics.anim != CHARACTER_TAILS * ANIMS_PER_CHARACTER + 56)
#define NOT_GLIDING(s)                                                                                                 \
  ((s)->graphics.anim != CHARACTER_KNUCKLES * ANIMS_PER_CHARACTER + 62 &&                                              \
   (s)->graphics.anim != CHARACTER_KNUCKLES * ANIMS_PER_CHARACTER + 63 &&                                              \
   (s)->graphics.anim != CHARACTER_KNUCKLES * ANIMS_PER_CHARACTER + 64)
/** Whether the two of them are pulled different ways. */
#define UPSIDE_DOWN_FROM(player)                                                                                       \
  (!GRAVITY_IS_INVERTED() != !((player)->unk54 & 8) || !((player)->unk5C & 0x100) != !GRAVITY_IS_INVERTED())

/** A room event that says whether a player holds on to another. */
struct HoldEvent {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 player;
  /* 0x02 */ u8 held;
};

struct CollisionBox;
u32 Coll_Player_Entity_RectIntersection(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p,
                                        struct CollisionBox *box);
s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32));
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer);
s32 sub_803FC64(s32 x, s32 y, s32 layer);
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation, s32 (*func)(s32, s32, u32, u8 *));
void Task_HandleLaunchPlayer(void);

// what the runs of this console's player meeting one who plays as Tails ask, as things are now, and then, held by them
#define TAILS_TIME(fought, bumped, touch, room)                                                                        \
  (TIME_IF(MP_TAILS_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)                                         \
   | TIME_IF(MP_TAILS_ON_THIS, gStagePlayer.unk28 == (u32)s) | TIME_IF(MP_TAILS_TEAM_RACE, gGameMode == 3)             \
   | TIME_IF(MP_TAILS_TEAM_HUNT, gGameMode == 5) | TIME_IF(MP_TAILS_OTHER_TEAM, IN_OTHER_TEAM(player))                 \
   | TIME_IF(MP_TAILS_FOUGHT, fought) | TIME_IF(MP_TAILS_HELD, player->unk4C & 0x20)                                   \
   | TIME_IF(MP_TAILS_READY, player->unk60 == 0) | TIME_IF(MP_TAILS_HOLDS, (touch) & 0x20)                             \
   | TIME_IF(MP_TAILS_MOVES, (s8)gStagePlayer.unk3D != 0)                                                              \
   | TIME_IF(MP_TAILS_KNUCKLES, gStagePlayer.character == CHARACTER_KNUCKLES)                                          \
   | TIME_IF(MP_TAILS_CARRIED, player->unk5C & 4) | TIME_IF(MP_TAILS_FLYING, !NOT_FLYING(s))                           \
   | TIME_IF(MP_TAILS_BUMPED, bumped) | TIME_IF(MP_TAILS_NO_OWN_BOX, playerSprite->hitboxes[1].index == -1)            \
   | TIME_IF(MP_TAILS_NO_BOX, s->hitboxes[1].index == -1) | TIME_IF(MP_TAILS_STRIKES, (touch) & 0x200000)              \
   | TIME_IF(MP_TAILS_WAS_IN_AIR, wasInAir) | TIME_IF(MP_TAILS_STOOD, someBool)                                        \
   | TIME_IF(MP_TAILS_LANDS, (touch) & 0x10028)                                                                        \
   | TIME_IF(MP_TAILS_TURNED_OVER, !GRAVITY_IS_INVERTED() != !(player->unk54 & 8))                                     \
   | TIME_IF(MP_TAILS_INVERTED, GRAVITY_IS_INVERTED())                                                                 \
   | TIME_IF(MP_TAILS_THEY_BELOW, player->y >= (gStagePlayer.y >> 8))                                                  \
   | TIME_IF(MP_TAILS_THEY_ABOVE, player->y <= (gStagePlayer.y >> 8)) | TIME_IF(MP_TAILS_ROOM, room))
#define TAILS_CARRIES_TIME(curls, inside, carried)                                                                     \
  (TIME_IF(MP_TAILS_CARRIES_CURLS, curls) | TIME_IF(MP_TAILS_CARRIES_FLYING, !NOT_FLYING(s))                           \
   | TIME_IF(MP_TAILS_CARRIES_PAST_LEFT, (gStagePlayer.x >> 8) > gStageCamera.minX)                                    \
   | TIME_IF(MP_TAILS_CARRIES_BEFORE_RIGHT, (gStagePlayer.x >> 8) < gStageCamera.maxX)                                 \
   | TIME_IF(MP_TAILS_CARRIES_TURNED_OVER, !GRAVITY_IS_INVERTED() != !(player->unk54 & 8))                             \
   | TIME_IF(MP_TAILS_CARRIES_HELD_OVER, !(player->unk5C & 0x100) != !GRAVITY_IS_INVERTED())                           \
   | TIME_IF(MP_TAILS_CARRIES_WAS_HELD, moveStateVal != 0)                                                             \
   | TIME_IF(MP_TAILS_CARRIES_INVERTED, GRAVITY_IS_INVERTED()) | TIME_IF(MP_TAILS_CARRIES_INSIDE, inside)              \
   | TIME_IF(MP_TAILS_CARRIES_CARRIED, carried)                                                                        \
   | TIME_IF(MP_TAILS_CARRIES_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ))

/** sa2__sub_801707C, 0x080140F8: has this console's player touch the linked player whose task it is, a Tails: one of
 * the same team hangs from Tails while they fly. */
void sa2__sub_801707C(void) {
  struct PlayerSprite2 *playerSprite;
  struct Sprite *s;
  struct MpPlayer *player;

  u8 someBool;
  u32 moveStateVal, val;
  s32 result;
  u8 unusedByte;

  playerSprite = &gStagePlayer.bodySprite->s;
  someBool = FALSE;
  player = TASK_DATA(gCurTask);
  s = &player->s;
  moveStateVal = (gStagePlayer.moveState >> 5) & 1;
#ifndef MATCHING
  bool32 wasInAir = (gStagePlayer.moveState >> 1) & 1;
#endif
  TIME_WALK_FROM(at, 0x080140F8);
  TIME_WALK(mpTailsRuns, at, TAILS_TIME(FALSE, FALSE, 0, FALSE));

  if (gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ && gStagePlayer.unk28 == (u32)s) {
    sa2__sub_8017F34();
    someBool = TRUE;
#ifndef MATCHING
    wasInAir = (gStagePlayer.moveState >> 1) & 1;
#endif
    TIME_WALK(mpTailsRuns, at, TAILS_TIME(FALSE, FALSE, 0, FALSE));
  }

  if (((gGameMode == 3 || gGameMode == 5) && IN_OTHER_TEAM(player)) || (gGameMode != 3 && gGameMode != 5))
  {
    if (TOLD(sa2__sub_8018300(), TIME_WALK(mpTailsRuns, at, TAILS_TIME(told, FALSE, 0, FALSE))) == 0) {
      return;
    }

    if (!(player->unk4C & MOVESTATE_20)) {
      return;
    }

    gStagePlayer.moveState &= ~MOVESTATE_20;
    player->unk4C = 0;
    return;
  }

  if ((s8)gStagePlayer.unk3D != 0 && gStagePlayer.character == CHARACTER_KNUCKLES) {
    return;
  }

  if (player->unk60 == 0 || (player->unk5C & 4)) {
    u32 someOtherBool;

    player->unk60 = 0;

    if (NOT_FLYING(s)) {
      if (TOLD(sa2__sub_80181E0(), TIME_WALK(mpTailsRuns, at, TAILS_TIME(FALSE, told, 0, FALSE)))) {
        if (!(player->unk4C & 0x20)) {
          return;
        }

        gStagePlayer.moveState &= ~MOVESTATE_20;
        player->unk4C = 0;
        return;
      }
    }

    if (NOT_FLYING(s) && (playerSprite->hitboxes[1].index != -1) && (s->hitboxes[1].index != -1)) {
      return;
    }

    someOtherBool = (gStagePlayer.moveState >> 1) & 1;
    val = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, player->unk54 >> 7 & 1, 1);
    TIME_WALK(mpTailsRuns, at, TAILS_TIME(FALSE, FALSE, val, FALSE));

    if ((player->unk4C & 0x20) && !(val & 0x20)) {
      gStagePlayer.moveState &= ~MOVESTATE_20;
    }

    player->unk4C = val;

    if (val & 0x200000) {
      player->unk60 = 30;
    }

    if (!(player->unk5C & 4)) {
      if ((someOtherBool || someBool) && (val & 0x10028 && !NOT_FLYING(s) && (!!GRAVITY_IS_INVERTED() != !(player->unk54 & 8)))) {
        s32 y;
        if (!GRAVITY_IS_INVERTED()) {
          result = PlayerSensorCast(MAX((gStagePlayer.y >> 8), player->y) + gStagePlayer.unkF, (gStagePlayer.x >> 8),
                          gStagePlayer.unk27, 8, &unusedByte, CODE(GetTileHeightAndRotation));
        } else {
          result = PlayerSensorCast(MIN((gStagePlayer.y >> 8), player->y) - gStagePlayer.unkF, (gStagePlayer.x >> 8),
                          gStagePlayer.unk27, -8, &unusedByte, CODE(GetTileHeightAndRotation));
        }

        TIME_WALK(mpTailsRuns, at, TAILS_TIME(FALSE, FALSE, 0, result - gStagePlayer.unkF > 0));
        if (result - gStagePlayer.unkF > 0) {
          gStagePlayer.moveState |= MOVESTATE_IA_OVERRIDE;
          gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;

          player->unk5C |= 4;
          STAND_UP(&gStagePlayer);
          TIME_WALK(mpTailsRuns, at, TAILS_TIME(FALSE, FALSE, 0, FALSE));

          {
            struct HoldEvent *event = CreateRoomEvent();
            TIME_WALK(mpTailsRuns, at, TAILS_TIME(FALSE, FALSE, 0, FALSE));
            event->type = ROOM_EVENT_8;
            event->player = player->unk56;
            event->held = 1;
          }

          if (!GRAVITY_IS_INVERTED()) {
            player->unk5C &= ~0x100;
          } else {
            player->unk5C |= 0x100;
          }
        }
      }

      if (!(player->unk5C & 4)) {
        return;
      }
    }

    gStagePlayer.unk40 = CHARSTATE_38;
    gStagePlayer.moveState |= MOVESTATE_IN_AIR;
    gStagePlayer.unk3D = 0;
    gStagePlayer.unk3E = 0;

    TIME_WALK(mpTailsCarriesRuns, at, 0);
    if (TOLD(PlayerCheckCrouchOrRoll(&gStagePlayer),
             TIME_WALK(mpTailsCarriesRuns, at, TAILS_CARRIES_TIME(told, FALSE, FALSE)))) {
      player->unk60 = 30;
      gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
      player->unk5C &= ~4;

    } else {
      if (NOT_FLYING(s) || (gStagePlayer.x >> 8) <= gStageCamera.minX || (gStagePlayer.x >> 8) >= gStageCamera.maxX
        || UPSIDE_DOWN_FROM(player) || moveStateVal != 0) {
        gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
        player->unk5C &= ~4;
        gStagePlayer.unk40 = CHARSTATE_IDLE;
        if (UPSIDE_DOWN_FROM(player)) {
          gStagePlayer.unk1C = 60;
        }
      } else {
        if (gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) {
          gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
          player->unk5C &= ~4;
        } else {
          s32 x, y;
          bool32 invertedGravity = GRAVITY_IS_INVERTED();
          player->unk5C |= 4;
          x = (player->x) << 8;

          if (!invertedGravity) {
            y = (player->y + (s->hitboxes[0].bottom) + 17) << 8;
            result = PlayerSensorCast((gStagePlayer.y >> 8) + gStagePlayer.unkF, (gStagePlayer.x >> 8), gStagePlayer.unk27, 8,
                            &unusedByte, CODE(GetTileHeightAndRotation));

            TIME_WALK(mpTailsCarriesRuns, at, TAILS_CARRIES_TIME(FALSE, result < 0, result >= 0));
            if (result < 0) {
              y += (result) << 8;
              gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
              gStagePlayer.moveState |= MOVESTATE_IN_AIR;
              player->unk5C &= ~4;
            }

          } else {
            y = (player->y + (s->hitboxes[0].top) - 17) << 8;
            result = PlayerSensorCast((gStagePlayer.y >> 8) - gStagePlayer.unkF, (gStagePlayer.x >> 8), gStagePlayer.unk27, -8,
                            &unusedByte, CODE(GetTileHeightAndRotation));

            TIME_WALK(mpTailsCarriesRuns, at, TAILS_CARRIES_TIME(FALSE, result < 0, result >= 0));
            if (result < 0) {
              y -= (result) << 8;
              gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
              gStagePlayer.moveState |= MOVESTATE_IN_AIR;
              player->unk5C &= ~4;
            }
          }
          gStagePlayer.x = x;
          gStagePlayer.y = y;
          if (player->unk5C & 4) {
            s32 speed = 0;
            gStagePlayer.speedAirX = speed;
#ifdef MATCHING
            // the original looks at which way is down here and does the same either way
            invertedGravity = GRAVITY_IS_INVERTED();
            if (!invertedGravity) {
              invertedGravity = 0;
            } else {
              invertedGravity = 0;
            }
#endif
            gStagePlayer.speedAirY = speed;
#ifdef MATCHING
            asm("" ::: "r2");
#endif
            gStagePlayer.moveState &= ~MOVESTATE_20;
          }
        }
      }
    }

    if (!(player->unk5C & 4)) {
      struct HoldEvent *event = CreateRoomEvent();
      TIME_WALK(mpTailsCarriesRuns, at, TAILS_CARRIES_TIME(FALSE, FALSE, FALSE));
      event->type = ROOM_EVENT_8;
      event->player = player->unk56;
      event->held = 0;
    }

    if (!GRAVITY_IS_INVERTED()) {
      player->unk5C &= ~0x100;
    } else {
      player->unk5C |= 0x100;
    }
  } else {
    player->unk60--;

    if (!(gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)) {
      return;
    }

    if (gStagePlayer.unk28 != (u32)s) {
      return;
    }

    val = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, player->unk54 >> 7 & 1, 0);
    TIME_WALK(mpTailsRuns, at, TAILS_TIME(FALSE, FALSE, val, FALSE));

    if ((player->unk4C & MOVESTATE_20) && !(val & MOVESTATE_20)) {
      gStagePlayer.moveState &= ~MOVESTATE_20;
    }

    player->unk4C = val;
  }
}

// and one who plays as Knuckles
#define KNUCKLES_TIME(fought, bumped, touch, inside, carried)                                                          \
  (TIME_IF(MP_KNUCKLES_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)                                      \
   | TIME_IF(MP_KNUCKLES_ON_THIS, gStagePlayer.unk28 == (u32)s) | TIME_IF(MP_KNUCKLES_TEAM_RACE, gGameMode == 3)       \
   | TIME_IF(MP_KNUCKLES_TEAM_HUNT, gGameMode == 5) | TIME_IF(MP_KNUCKLES_OTHER_TEAM, IN_OTHER_TEAM(player))           \
   | TIME_IF(MP_KNUCKLES_FOUGHT, fought) | TIME_IF(MP_KNUCKLES_HELD, player->unk4C & 0x20)                             \
   | TIME_IF(MP_KNUCKLES_READY, player->unk60 == 0) | TIME_IF(MP_KNUCKLES_HOLDS, (touch) & 0x20)                       \
   | TIME_IF(MP_KNUCKLES_MOVES, (s8)gStagePlayer.unk3D != 0)                                                           \
   | TIME_IF(MP_KNUCKLES_TAILS, gStagePlayer.character == CHARACTER_TAILS)                                             \
   | TIME_IF(MP_KNUCKLES_CARRIED, carried) | TIME_IF(MP_KNUCKLES_GLIDING, !NOT_GLIDING(s))                             \
   | TIME_IF(MP_KNUCKLES_BUMPED, bumped) | TIME_IF(MP_KNUCKLES_NO_OWN_BOX, playerSprite->hitboxes[1].index == -1)      \
   | TIME_IF(MP_KNUCKLES_NO_BOX, s->hitboxes[1].index == -1) | TIME_IF(MP_KNUCKLES_STRIKES, (touch) & 0x200000)        \
   | TIME_IF(MP_KNUCKLES_INSIDE, inside)                                                                               \
   | TIME_IF(MP_KNUCKLES_SAME_WAY, ((player->unk54 >> 7) & 1) == gStagePlayer.unk27)                                   \
   | TIME_IF(MP_KNUCKLES_TURNED_OVER, !GRAVITY_IS_INVERTED() != !(player->unk54 & 8))                                  \
   | TIME_IF(MP_KNUCKLES_INVERTED, GRAVITY_IS_INVERTED())                                                              \
   | TIME_IF(MP_KNUCKLES_BELOW, (gStagePlayer.y >> 8) > player->y)                                                     \
   | TIME_IF(MP_KNUCKLES_ABOVE, (gStagePlayer.y >> 8) < player->y)                                                     \
   | TIME_IF(MP_KNUCKLES_FLIPPED, s->frameFlags & SPRITE_FLAG_X_FLIP))
#define KNUCKLES_CARRIES_TIME(curls, inside, carried)                                                                  \
  (TIME_IF(MP_KNUCKLES_CARRIES_CURLS, curls) | TIME_IF(MP_KNUCKLES_CARRIES_GLIDING, !NOT_GLIDING(s))                   \
   | TIME_IF(MP_KNUCKLES_CARRIES_PAST_LEFT, (gStagePlayer.x >> 8) > gStageCamera.minX)                                 \
   | TIME_IF(MP_KNUCKLES_CARRIES_BEFORE_RIGHT, (gStagePlayer.x >> 8) < gStageCamera.maxX)                              \
   | TIME_IF(MP_KNUCKLES_CARRIES_TURNED_OVER, !GRAVITY_IS_INVERTED() != !(player->unk54 & 8))                          \
   | TIME_IF(MP_KNUCKLES_CARRIES_HELD_OVER, !(player->unk5C & 0x100) != !GRAVITY_IS_INVERTED())                        \
   | TIME_IF(MP_KNUCKLES_CARRIES_WAS_HELD, moveStateVal != 0)                                                          \
   | TIME_IF(MP_KNUCKLES_CARRIES_INVERTED, GRAVITY_IS_INVERTED()) | TIME_IF(MP_KNUCKLES_CARRIES_INSIDE, inside)        \
   | TIME_IF(MP_KNUCKLES_CARRIES_CARRIED, carried)                                                                     \
   | TIME_IF(MP_KNUCKLES_CARRIES_FLIPPED, s->frameFlags & SPRITE_FLAG_X_FLIP))

/** sa2__sub_8017670, 0x080146F0: has this console's player touch the linked player whose task it is, a Knuckles: one
 * of the same team rides on Knuckles while they glide. */
void sa2__sub_8017670(void) {
  struct PlayerSprite2 *playerSprite;
  struct Sprite *s;
  struct MpPlayer *player;

  u32 moveStateVal, val;
  s32 result;
  u8 unusedByte;

  playerSprite = &gStagePlayer.bodySprite->s;
  player = TASK_DATA(gCurTask);
  s = &player->s;
  moveStateVal = (gStagePlayer.moveState >> 5) & 1;
  TIME_WALK_FROM(at, 0x080146F0);
  TIME_WALK(mpKnucklesRuns, at, KNUCKLES_TIME(FALSE, FALSE, 0, FALSE, player->unk5C & 4));

  if (gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ && gStagePlayer.unk28 == (u32)s) {
    sa2__sub_8017F34();
    TIME_WALK(mpKnucklesRuns, at, KNUCKLES_TIME(FALSE, FALSE, 0, FALSE, player->unk5C & 4));
  }

  if ((IS_TEAM_MODE() && IN_OTHER_TEAM(player)) || !IS_TEAM_MODE())
  {
    if (!TOLD(sa2__sub_8018300(), TIME_WALK(mpKnucklesRuns, at, KNUCKLES_TIME(told, FALSE, 0, FALSE, FALSE)))) {
      return;
    }

    if (!(player->unk4C & 0x20)) {
      return;
    }

    gStagePlayer.moveState &= ~MOVESTATE_20;
    player->unk4C = 0;
    return;
  }

  if ((s8)gStagePlayer.unk3D != 0 && gStagePlayer.character == CHARACTER_TAILS) {
    return;
  }

  if (player->unk60 == 0 || (player->unk5C & 4)) {
    player->unk60 = 0;
    if (NOT_GLIDING(s)) {
      if (TOLD(sa2__sub_80181E0(), TIME_WALK(mpKnucklesRuns, at, KNUCKLES_TIME(FALSE, told, 0, FALSE, FALSE)))) {
        if (!(player->unk4C & 0x20)) {
          return;
        }
        gStagePlayer.moveState &= ~MOVESTATE_20;
        player->unk4C = 0;
        return;
      }

      if (NOT_GLIDING(s) && (playerSprite->hitboxes[1].index != -1) && (s->hitboxes[1].index != -1)) {
        return;
      }
    }

    {
      s8 rect[4] = { -gStagePlayer.unkE, -gStagePlayer.unkF, gStagePlayer.unkE, gStagePlayer.unkF };
      TIME_MEMCPY(IW, IW, 4);
      TIME_WALK(mpKnucklesRuns, at, 0);
      val = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, player->unk54 >> 7 & 1, 1);
      TIME_WALK(mpKnucklesRuns, at, KNUCKLES_TIME(FALSE, FALSE, val, FALSE, player->unk5C & 4));

      if (player->unk4C & 0x20 && !(val & 0x20)) {
        gStagePlayer.moveState &= ~MOVESTATE_20;
      }

      player->unk4C = val;

      if (val & 0x200000) {
        player->unk60 = 30;
      }

      if (TOLD(Coll_Player_Entity_RectIntersection(s, player->x, player->y, &gStagePlayer, (struct CollisionBox *)rect),
               TIME_WALK(mpKnucklesRuns, at, KNUCKLES_TIME(FALSE, FALSE, 0, told, player->unk5C & 4)))) {
        u8 temp = ((player->unk54 >> 7) & 1);
        if ((temp == gStagePlayer.unk27) && !NOT_GLIDING(s) && !GRAVITY_IS_INVERTED() == !(player->unk54 & 8)) {
          if ((!GRAVITY_IS_INVERTED() && (gStagePlayer.y >> 8) > player->y)
            || (GRAVITY_IS_INVERTED() && (gStagePlayer.y >> 8) < player->y)) {
            gStagePlayer.moveState |= MOVESTATE_IA_OVERRIDE;
            do {
              STAND_UP(&gStagePlayer);
            } while (0);
            TIME_WALK(mpKnucklesRuns, at, KNUCKLES_TIME(FALSE, FALSE, 0, FALSE, player->unk5C & 4));
            gStagePlayer.speedGroundX = 0;
            gStagePlayer.speedAirX = 0;
            gStagePlayer.unk40 = CHARSTATE_IDLE;
            gStagePlayer.unk3D = 0;
            gStagePlayer.unk3E = 0;
            if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
              gStagePlayer.moveState &= ~MOVESTATE_FACING_LEFT;
            } else {
              gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
            }
            if (!(player->unk5C & 4)) {
              {
                struct HoldEvent *event = CreateRoomEvent();
                TIME_WALK(mpKnucklesRuns, at, KNUCKLES_TIME(FALSE, FALSE, 0, FALSE, TRUE));
                event->type = ROOM_EVENT_8;
                event->player = player->unk56;
                event->held = 1;
              }
              if (!GRAVITY_IS_INVERTED()) {
                player->unk5C &= ~0x100;
              } else {
                player->unk5C |= 0x100;
              }
            }
            player->unk5C |= 4;
          }
        }
      }

      if (!(player->unk5C & 4)) {
        return;
      }

      TIME_WALK(mpKnucklesCarriesRuns, at, 0);
      if (TOLD(PlayerCheckCrouchOrRoll(&gStagePlayer),
               TIME_WALK(mpKnucklesCarriesRuns, at, KNUCKLES_CARRIES_TIME(told, FALSE, FALSE)))
          != 0) {
        player->unk60 = 30;
        gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
        player->unk5C &= ~0x4;
        return;
      }

      if (NOT_GLIDING(s) || (gStagePlayer.x >> 8) <= gStageCamera.minX || (gStagePlayer.x >> 8) >= gStageCamera.maxX
        || UPSIDE_DOWN_FROM(player) || moveStateVal != 0) {
        gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
        player->unk5C &= ~4;
        gStagePlayer.unk40 = CHARSTATE_IDLE;
        if (UPSIDE_DOWN_FROM(player)) {
          player->unk60 = 30;
        }

        return;
      }
      {
        s32 x, y;
        s32 playerUnk17 = gStagePlayer.unkF;
        bool32 gravityInverted = GRAVITY_IS_INVERTED();
        x = (player->x) << 8;

        if (!(gravityInverted)) {
          y = (player->y + (s->hitboxes[0].top)) - rect[3] << 8;
          result = sa2__sub_801F100((player->y + (s->hitboxes[0].top) - rect[3]) - playerUnk17, (x >> 8), gStagePlayer.unk27, -8,
                          CODE(sa2__sub_801EC3C));

          TIME_WALK(mpKnucklesCarriesRuns, at, KNUCKLES_CARRIES_TIME(FALSE, result < 0, result >= 0));
          if (result < 0) {
            y -= (result) << 8;
            gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
            gStagePlayer.moveState |= MOVESTATE_IN_AIR;
            player->unk5C &= ~4;
          }
        } else {
          y = (player->y + (s->hitboxes[0].bottom) + rect[3]) << 8;
          result = sa2__sub_801F100(((player->y + (s->hitboxes[0].bottom) + rect[3]) + playerUnk17), (x >> 8), gStagePlayer.unk27,
                          8, CODE(sa2__sub_801EC3C));

          TIME_WALK(mpKnucklesCarriesRuns, at, KNUCKLES_CARRIES_TIME(FALSE, result < 0, result >= 0));
          if (result < 0) {
            y += (result) << 8;
            gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
            gStagePlayer.moveState |= MOVESTATE_IN_AIR;
            player->unk5C &= ~4;
          }
        }
        gStagePlayer.x = x;
        gStagePlayer.y = y;
      }

      if ((player->unk5C & 4)) {
        gStagePlayer.moveState |= MOVESTATE_STOOD_ON_OBJ;
        gStagePlayer.moveState &= ~MOVESTATE_SPIN_ATTACK;
        gStagePlayer.moveState &= ~MOVESTATE_IN_AIR;

        gStagePlayer.unk28 = (u32)s;
        gStagePlayer.speedAirY = 0;

        if ((s->frameFlags & SPRITE_FLAG_X_FLIP)) {
          gStagePlayer.moveState &= ~MOVESTATE_FACING_LEFT;
        } else {
          gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
        }
      }

      if (!(player->unk5C & 4)) {
        struct HoldEvent *event = CreateRoomEvent();
        TIME_WALK(mpKnucklesCarriesRuns, at, KNUCKLES_CARRIES_TIME(FALSE, FALSE, FALSE));
        event->type = ROOM_EVENT_8;
        event->player = player->unk56;
        event->held = 0;
      }

      if (!GRAVITY_IS_INVERTED()) {
        player->unk5C &= ~0x100;
      } else {
        player->unk5C |= 0x100;
      }
    }
  } else {
    player->unk60--;

    if (!(gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)) {
      return;
    }

    if (gStagePlayer.unk28 != (u32)s) {
      return;
    }

    val = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, player->unk54 >> 7 & 1, 0);
    TIME_WALK(mpKnucklesRuns, at, KNUCKLES_TIME(FALSE, FALSE, val, FALSE, FALSE));

    if ((player->unk4C & MOVESTATE_20) && !(val & MOVESTATE_20)) {
      gStagePlayer.moveState &= ~MOVESTATE_20;
    }

    player->unk4C = val;
  }
}

/** sa2__sub_8017F34, 0x08014FD8: moves this console's player with the linked player they stand on, out of the ground. */
void sa2__sub_8017F34(void) {
  struct MpPlayer *player = TASK_DATA(gCurTask);
  s32 result;

  if ((ABS(player->unk44) > 0x80) || (ABS(player->unk48) > 0x80)) {
    gStagePlayer.moveState &= ~0x8;
    gStagePlayer.moveState |= 2;
    player->unk60 = 30;
    return;
  }

  gStagePlayer.x += player->unk44 << 8;
  if (!GRAVITY_IS_INVERTED()) {
    gStagePlayer.y += (player->unk48 << 8) + 256;
  } else {
    gStagePlayer.y += (player->unk48 << 8) - 512;
  }

  if (player->unk48 < 0) {
    result = sa2__sub_801F100((gStagePlayer.y >> 8) - gStagePlayer.unkF, (gStagePlayer.x >> 8), gStagePlayer.unk27, -8,
                    CODE(sa2__sub_801EC3C));
    if (result < 0) {
      gStagePlayer.y -= (result) << 8;
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      player->unk60 = 30;
    }
  } else if (player->unk48 > 0) {
    result = sa2__sub_801F100((gStagePlayer.y >> 8) + gStagePlayer.unkF, (gStagePlayer.x >> 8), gStagePlayer.unk27, 8,
                    CODE(sa2__sub_801EC3C));
    if (result < 0) {
      gStagePlayer.y += (result) << 8;
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      player->unk60 = 30;
    }
  }

  if (player->unk44 < 0) {
    result = sa2__sub_801F100((gStagePlayer.x >> 8) - gStagePlayer.unkE, (gStagePlayer.y >> 8), gStagePlayer.unk27, -8,
                    CODE(sub_803FC64));
    if (result < 0) {
      gStagePlayer.x -= (result) << 8;
    }
    return;
  } else if (player->unk44 > 0) {
    result = sa2__sub_801F100((gStagePlayer.x >> 8) + gStagePlayer.unkE, (gStagePlayer.y >> 8), gStagePlayer.unk27, 8,
                    CODE(sub_803FC64));
    if (result < 0) {
      gStagePlayer.x += (result) << 8;
    }
    return;
  }
}

/** sa2__sub_80181E0, 0x08015160: throws this console's player back from the linked player when both attack. */
bool32 sa2__sub_80181E0(void) {
  struct PlayerSprite2 *sprPlayer = &gStagePlayer.bodySprite->s;
  struct MpPlayer *player = TASK_DATA(gCurTask);
  struct Sprite *s = &player->s;

  u32 val;

  if ((sprPlayer->hitboxes[1].index != -1) && (s->hitboxes[1].index != -1)) {
    val = sa2__sub_800DA4C(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1);

    if ((val & 1)) {
      if ((s8)gStagePlayer.unk3D == 0 && (val & 0x20000)) {
        if (gStagePlayer.speedAirX > 0) {
          gStagePlayer.speedAirX = -gStagePlayer.speedAirX;
          gStagePlayer.speedGroundX = -gStagePlayer.speedGroundX;
        }
      } else if ((s8)gStagePlayer.unk3D == 0 && (val & 0x40000)) {
        if (gStagePlayer.speedAirX < 0) {
          gStagePlayer.speedAirX = -gStagePlayer.speedAirX;
          gStagePlayer.speedGroundX = -gStagePlayer.speedGroundX;
        }
      }

      if (val & 0x100000 && gStagePlayer.speedAirY > 0) {
        gStagePlayer.speedAirY = -gStagePlayer.speedAirY;
      }
      player->unk60 = 30;
      return TRUE;
    }
  }

  if (gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ && gStagePlayer.unk28 == (u32)s) {
    gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    gStagePlayer.moveState |= MOVESTATE_IN_AIR;
  }
  return FALSE;
}

/** Task_HandleLaunchPlayer, 0x08015628: launches the player once Amy's hammer has swung. */
void Task_HandleLaunchPlayer(void) {
  struct PlayerSprite2 *sprPlayer = &gStagePlayer.bodySprite->s;

  if (sprPlayer->frameFlags & SPRITE_FLAG_ANIM_OVER) {
    s16 *airSpeed = TASK_DATA(gCurTask);
    gStagePlayer.moveState &= ~MOVESTATE_IGNORE_INPUT;
    gStagePlayer.moveState &= ~MOVESTATE_800000;
    gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    gStagePlayer.moveState |= MOVESTATE_IN_AIR;
    gStagePlayer.moveState &= ~MOVESTATE_100;
    gStagePlayer.unk40 = CHARSTATE_SPRING_B;
    sprPlayer->prevVariant = -1;
    STAND_UP(&gStagePlayer);
    m4aSongNumStart(SE_SPRING);
    gStagePlayer.speedAirY = *airSpeed;
    TaskDestroy(gCurTask);
    return;
  }

  if ((s8)gStagePlayer.unk40 != CHARSTATE_AMY_SA1_JUMP) {
    gStagePlayer.moveState &= ~MOVESTATE_IGNORE_INPUT;
    gStagePlayer.moveState &= ~MOVESTATE_800000;
    TaskDestroy(gCurTask);
  }
}

/** LaunchPlayer, 0x08015708: has the player swing first, and be launched at that speed after. */
void LaunchPlayer(s16 airSpeedY) {
  struct Task *t = TaskCreate(CODE(Task_HandleLaunchPlayer), sizeof(s16), 0x2000, 0, NULL);
  s16 *airSpeed = TASK_DATA(t);
  *airSpeed = airSpeedY;
  gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
  gStagePlayer.unk38 = 0;
  gStagePlayer.unk40 = CHARSTATE_AMY_SA1_JUMP;
  gStagePlayer.moveState |= MOVESTATE_800000;
}

/** sa2__sub_8018120, 0x0801575C: has this console's player touch a linked player who carries nobody. */
void sa2__sub_8018120(void) {
  struct MpPlayer *player = TASK_DATA(gCurTask);
  struct Sprite *s = &player->s;
  if (gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ && gStagePlayer.unk28 == (u32)s) {
      gStagePlayer.x += player->unk44 << 8;
    gStagePlayer.y += (player->unk48 << 8) + 256;

  }

  if (sa2__sub_8018300() && (player->unk4C & 0x20)) {
    gStagePlayer.moveState &= ~MOVESTATE_20;
    player->unk4C = 0;
  }
}
