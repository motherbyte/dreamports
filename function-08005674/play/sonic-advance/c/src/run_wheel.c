// The run wheel: a wheel on a track that a character stands on and runs on the spot. Running pushes it along its
// track, as far as the track goes, and it rolls back to its start once nobody runs on it, clattering faster the
// faster it turns.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/run_wheel.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "run_wheel.h"
#include "extra_hooks.h"

// the wheel's animation, the tiles it takes, and its two ways of turning
#define ANIM_RUN_WHEEL 542
#define TILES_RUN_WHEEL 16
#define VARIANT_TURNING_BACK 0
#define VARIANT_TURNING_ON 1
// drawn again from its first frame
#define VARIANT_NONE 0xFF
// a hitbox that isn't there
#define HITBOX_INACTIVE -1
// a player's state: in the air, standing on an object, dead, held by an object, and Amy's hammer swing
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x00400000
#define MOVESTATE_4000000 0x04000000
// what a player has: kept on the object it stands on
#define ITEM_EFFECT_TELEPORT 0x80
// what sub_80096B0 says when a player lands on top
#define ON_TOP 0x8
// the characters, the first player, and the states of a character the wheel looks at
#define CHARACTER_SONIC 0
#define CHARACTER_AMY 3
#define PLAYER_1 0
#define CHARSTATE_2 2
#define CHARSTATE_15 15
#define UNK3E_3 3
// how long the track is for each of its entity's third number, in 256ths of a 3200th of a pixel
#define TRACK_PER_LENGTH 4320
// the track's direction, an eighth of a turn for each of its entity's first number, of a turn of 1024
#define DIRECTION_SHIFT 7
#define ONE_CYCLE 0x3FF
// how much smaller than the sine a step along the track is, and than the wheel's place its distance along it
#define DIRECTION_SLOWNESS 6000
#define ALONG_SLOWNESS 3200
// how much slower than the wheel its animation is
#define ANIM_SLOWNESS 28
// what the wheel loses each frame nobody runs on it, and what it's slower than its runner by
#define SPEED_LOSS 12
#define SPEED_BEHIND 16
// the fastest the wheel goes along its track
#define SPEED_MOST 0xB20
// the fastest a character leaves the wheel through the air, and lands on it again
#define SPEED_LEAVING_MOST 0x120
#define SPEED_LANDING_MOST 0x240
// what a runner loses each frame the wheel rolls back, and the fastest it runs back and on
#define RUNNER_LOSS 64
#define RUNNER_BACK_MOST 0x900
#define RUNNER_ON_MOST 0x480
// the wheel's three clatters, the speeds under which the first two sound, and how many frames between each
#define SE_RUN_WHEEL_A 212
#define SE_RUN_WHEEL_B 213
#define SE_RUN_WHEEL_C 214
#define SPEED_SLOW 0x500
#define SPEED_MIDDLE 0x820
#define FRAMES_SLOW 25
#define FRAMES_MIDDLE 16
#define FRAMES_FAST 8

extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])

/** The wheel's task: its entity, its sprite, how long its track is, how far along it the wheel is, how fast it goes,
 *  how fast it went last frame, the frames it has turned, for its clatter, and its track's direction. */
struct RunWheel {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 track;
  /* 0x40 */ s32 along;
  /* 0x44 */ s32 speed;
  /* 0x48 */ s32 lastSpeed;
  /* 0x4C */ u16 frames;
  /* 0x4E */ u8 direction;
};

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
void VramFree(void *addr);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);

/** CreateEntity_RunWheel, 0x0808E484: the wheel's task for its entity on the map, still at the start of its track,
 *  and its sprite. Its entity's third number is its track's length and its first the track's direction. */
void CreateEntity_RunWheel(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_RunWheel), sizeof(struct RunWheel), 0x2000, 0, CODE(TaskDestructor_RunWheel));
  struct RunWheel *wheel = TASK_DATA(t);
  struct Sprite *s = &wheel->s;

  wheel->base.regionX = regionX;
  wheel->base.regionY = regionY;
  wheel->base.me = me;
  wheel->base.meX = me->x;
  wheel->base.id = id;

  wheel->track = me->d[2] * TRACK_PER_LENGTH;
  wheel->along = 0;
  wheel->direction = (s8)me->d[0];
  wheel->speed = 0;
  wheel->frames = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_RUN_WHEEL);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_RUN_WHEEL;
  s->variant = VARIANT_TURNING_ON;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = VARIANT_NONE;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
}

/** Task_RunWheel, 0x0808E5A8: the wheel drawn where it is along its track, gone once it's too far off the screen.
 *  Each character either runs on it, when it stands on it, or can land on it. It turns only while it moves. */
void Task_RunWheel(void) {
  struct RunWheel *wheel = TASK_DATA(gCurTask);
  struct Sprite *s = &wheel->s;
  struct MapEntity *me = wheel->base.me;
  s32 worldX, worldY;
  s32 wheelX, wheelY;
  s32 theta;
  s32 i;

  worldX = TO_WORLD_POS(wheel->base.meX, wheel->base.regionX);
  worldY = TO_WORLD_POS(me->y, wheel->base.regionY);

  theta = (wheel->direction << DIRECTION_SHIFT) & ONE_CYCLE;
  wheelX = worldX + Div(COS(theta), DIRECTION_SLOWNESS) * Div(wheel->along, ALONG_SLOWNESS);

  theta = (wheel->direction << DIRECTION_SHIFT) & ONE_CYCLE;
  wheelY = worldY + Div(SIN(theta), DIRECTION_SLOWNESS) * Div(wheel->along, ALONG_SLOWNESS);

  s->x = wheelX - gStageCamera.x;
  s->y = wheelY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
#ifndef MATCHING
    // Bug fixes: going, it lets go of each character that stands on it, who is in the air from then on; the
    // cartridge leaves them standing on a wheel that is gone (runwheels.js)
    if (sa_fixes_on()) {
      i = 0;
      do {
        if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && PLAYER_AT(i).unk28 == (u32)s) {
          PLAYER_AT(i).unk28 = 0;
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
          PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_TELEPORT;
        }
      } while (++i < (s8)gUnknown_03005088);
    }
#endif
    SET_MAP_ENTITY_NOT_INITIALIZED(me, wheel->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  i = 0;
  do {
    if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && PLAYER_AT(i).unk28 == (u32)s) {
      RunWheel_CarryRider(wheel, s, worldX, worldY, &PLAYER_AT(i));
    } else {
      RunWheel_WaitForRider(wheel, s, worldX, worldY, &PLAYER_AT(i));
    }
  } while (++i < (s8)gUnknown_03005088);

  if (wheel->speed) {
    UpdateSpriteAnimation(s);
  }

  DisplaySprite(s);
}

/** RunWheel_WaitForRider, 0x0808E788: the wheel for a character that doesn't stand on it. A character alive can
 *  land on it, and then stands on it at the wheel's speed, kept on it; Knuckles on a wall is only stopped by it.
 *  For the first player it also slows a little, rolls on along its track or back to its start, where it stops,
 *  turns the way it rolls and clatters. */
bool32 RunWheel_WaitForRider(struct RunWheel *wheel, struct Sprite *s, s32 worldX, s32 worldY,
                             struct StagePlayer *p) {
  s32 wheelX, wheelY;
  u32 newVariant;

  if (!(p->moveState & MOVESTATE_DEAD)) {
    if (sub_80549FC()) {
      wheelX = (s16)(worldX + Div(COS(((wheel->direction * 0x80) & ONE_CYCLE)), DIRECTION_SLOWNESS)
                                * Div(wheel->along, ALONG_SLOWNESS));
      wheelY = (s16)(worldY + Div(SIN(((wheel->direction * 0x80) & ONE_CYCLE)), DIRECTION_SLOWNESS)
                                * Div(wheel->along, ALONG_SLOWNESS));

      sub_80096B0(s, wheelX, wheelY, p);
    } else {
      if (sub_80096B0(s, s->x + gStageCamera.x, s->y + gStageCamera.y, p) & ON_TOP) {
        p->moveState |= MOVESTATE_STOOD_ON_OBJ;
        p->unk28 = (u32)s;
        wheel->lastSpeed = 0;
        wheel->frames = 0;

        p->speedGroundX = wheel->speed;
        p->itemEffect |= ITEM_EFFECT_TELEPORT;

        p->moveState &= ~MOVESTATE_IA_OVERRIDE;
      }
    }
  }

  if (p->playerId == PLAYER_1) {
    s32 v;
    if (Div(wheel->speed, ANIM_SLOWNESS) < 0) {
      v = -Div(wheel->speed, ANIM_SLOWNESS);
    } else {
      v = +Div(wheel->speed, ANIM_SLOWNESS);
    }
    s->animSpeed = v;

    wheel->speed -= SPEED_LOSS;
    wheel->along += wheel->speed;

    if (wheel->along > wheel->track) {
      wheel->along = wheel->track;
    }

    if (wheel->along < 0) {
      wheel->along = 0;
      wheel->speed = 0;
    }

    newVariant = ((u32)~wheel->speed >> 31);
    if (s->variant != newVariant) {
      s->variant = newVariant;
      s->prevVariant = VARIANT_NONE;
    }

    wheel->frames++;

    if ((u32)wheel->speed + SPEED_SLOW - 1 < SPEED_SLOW * 2 - 1) {
      if (wheel->speed != 0) {
        if (Mod(wheel->frames, FRAMES_SLOW) == 0) {
          m4aSongNumStart(SE_RUN_WHEEL_A);
        }
      }
    } else if ((u32)wheel->speed + SPEED_MIDDLE - 1 < SPEED_MIDDLE * 2 - 1) {
      if (Mod(wheel->frames, FRAMES_MIDDLE) == 0) {
        m4aSongNumStart(SE_RUN_WHEEL_B);
      }
    } else {
      if (Mod(wheel->frames, FRAMES_FAST) == 0) {
        m4aSongNumStart(SE_RUN_WHEEL_C);
      }
    }
  }
  return TRUE;
}

/** RunWheel_CarryRider, 0x0808E98C: the wheel for a character that stands on it. The character is kept on top of
 *  it, and across with it while it runs on the ground. Jumping off lets go of it, no faster through the air than
 *  the wheel allows, and Amy's hammer swing stops the wheel. The first player's running drives the wheel, twice as
 *  fast as it runs on, along its track as far as the track goes; the wheel rolling back pulls the runner back, and
 *  both stop at the start. It turns the way it goes and clatters. A partner only takes the wheel's speed. A
 *  character dead, or in its fifteenth state, is let go of. */
bool32 RunWheel_CarryRider(struct RunWheel *wheel, struct Sprite *s, s32 worldX, s32 worldY, struct StagePlayer *p) {
  s32 wheelX, wheelY;
  // the original keeps the runner's speed in this register, which the console's compiler doesn't choose by itself
#ifdef MATCHING
  register s32 runnerSpeed asm("r1");
#else
  s32 runnerSpeed;
#endif
  s32 most;

  if ((s8)p->unk40 != CHARSTATE_15 && !(p->moveState & MOVESTATE_DEAD)) {
    if (sub_80549FC()) {
      wheelX = (s16)(worldX + Div(COS(((wheel->direction * 0x80) & ONE_CYCLE)), DIRECTION_SLOWNESS)
                                * Div(wheel->along, ALONG_SLOWNESS));
      wheelY = (s16)(worldY + Div(SIN(((wheel->direction * 0x80) & ONE_CYCLE)), DIRECTION_SLOWNESS)
                                * Div(wheel->along, ALONG_SLOWNESS));

      sub_80096B0(s, wheelX, wheelY, p);
    } else if ((p->moveState & MOVESTATE_STOOD_ON_OBJ) && p->unk28 == (u32)s) {
      p->y = (s->y + gStageCamera.y + s->hitboxes[0].top - p->unkF) << 8;

      if ((p->moveState & MOVESTATE_IN_AIR) || *(s8 *)&p->unk3E) {
        wheel->frames = 0;

        if (p->moveState & MOVESTATE_IN_AIR) {
          p->unk28 = 0;
          p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;

          if ((p->character != CHARACTER_AMY) || !(p->moveState & MOVESTATE_4000000)) {
            p->speedAirX = (p->speedAirX < -SPEED_LEAVING_MOST)  ? -SPEED_LEAVING_MOST
                           : (p->speedAirX > SPEED_LEAVING_MOST) ? SPEED_LEAVING_MOST
                                                                 : p->speedAirX;
          } else {
            wheel->speed = 0;
          }
          p->itemEffect &= ~ITEM_EFFECT_TELEPORT;
        } else {
          if (sub_80096B0(s, s->x + gStageCamera.x, s->y + gStageCamera.y, p) & ON_TOP) {
            p->moveState |= MOVESTATE_STOOD_ON_OBJ;
            p->unk28 = (u32)s;

            p->speedGroundX = (p->speedGroundX < -SPEED_LANDING_MOST)  ? -SPEED_LANDING_MOST
                              : (p->speedGroundX > SPEED_LANDING_MOST) ? SPEED_LANDING_MOST
                                                                       : p->speedGroundX;

            p->itemEffect |= ITEM_EFFECT_TELEPORT;
          }
        }
      } else {
        p->x = ((worldX + Div(COS(((wheel->direction * 0x80) & ONE_CYCLE)), DIRECTION_SLOWNESS)
                            * Div(wheel->along, ALONG_SLOWNESS))
                << 8)
               - p->speedAirX;
      }

      if (p->playerId == PLAYER_1) {
        if (Div(wheel->speed, ANIM_SLOWNESS) < 0) {
          s->animSpeed = -Div(wheel->speed, ANIM_SLOWNESS);
        } else {
          s->animSpeed = +Div(wheel->speed, ANIM_SLOWNESS);
        }

        if ((p->character != CHARACTER_AMY) || ((s8)p->unk40 != CHARSTATE_2)) {
          wheel->speed = p->speedGroundX - SPEED_BEHIND;
        } else {
          wheel->speed = p->speedGroundX;
        }

        if (wheel->speed > 0) {
          wheel->speed *= 2;
        }

        if (wheel->speed > SPEED_MOST) {
          wheel->speed = SPEED_MOST;
        }

        wheel->along += wheel->speed;

        if (wheel->along > wheel->track) {
          wheel->along = wheel->track;

          if (wheel->speed < 0) {
            wheel->speed = 0;
          }
        }

        if (wheel->speed < 0) {
          if (p->speedGroundX <= 0) {
            if ((p->character != CHARACTER_SONIC) || ((s8)p->unk3E != UNK3E_3)) {
              p->speedGroundX -= RUNNER_LOSS;
            }
          }
        }

        runnerSpeed = (u16)p->speedGroundX;
        // kept between the fastest it runs back and on
        if (p->speedGroundX < (most = -RUNNER_BACK_MOST) || p->speedGroundX > (most = RUNNER_ON_MOST)) {
          runnerSpeed = most;
        }
        p->speedGroundX = runnerSpeed;

        if (wheel->along < 0) {
          wheel->along = 0;
          wheel->speed = 0;

          {
            // and the runner's state in this one
#ifdef MATCHING
            register s32 state asm("r2") = (s8)p->unk3E;
#else
            s32 state = (s8)p->unk3E;
#endif
            if ((state == 0) && (s16)runnerSpeed < 0) {
              p->speedGroundX = state;
            }
#ifdef MATCHING
            asm("" ::"r"(runnerSpeed));
#endif
          }

          s->prevVariant = VARIANT_NONE;
          s->variant = VARIANT_TURNING_ON;
        }

        if (wheel->speed >= 0) {
          if (wheel->lastSpeed <= 0) {
            s->prevVariant = VARIANT_NONE;
            s->variant = VARIANT_TURNING_ON;
          }
        } else {
          if (wheel->lastSpeed >= 0) {
            s->prevVariant = VARIANT_NONE;
            s->variant = VARIANT_TURNING_BACK;
          }
        }

        wheel->frames++;

        if ((u32)wheel->speed + SPEED_SLOW - 1 < SPEED_SLOW * 2 - 1) {
          if (wheel->speed != 0) {
            if (Mod(wheel->frames, FRAMES_SLOW) == 0) {
              m4aSongNumStart(SE_RUN_WHEEL_A);
            }
          }
        } else if ((u32)wheel->speed + SPEED_MIDDLE - 1 < SPEED_MIDDLE * 2 - 1) {
          if (Mod(wheel->frames, FRAMES_MIDDLE) == 0) {
            m4aSongNumStart(SE_RUN_WHEEL_B);
          }
        } else {
          if (Mod(wheel->frames, FRAMES_FAST) == 0) {
            m4aSongNumStart(SE_RUN_WHEEL_C);
          }
        }

        wheel->lastSpeed = wheel->speed;
      } else if (wheel->speed > 0) {
        p->speedGroundX = (wheel->speed >> 1);
      } else {
        p->speedGroundX = (wheel->speed);
      }
    } else {
      if ((p->moveState & MOVESTATE_STOOD_ON_OBJ) && p->unk28 == (u32)s) {
        p->unk28 = 0;
        p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      }
    }
  } else {
    if ((p->moveState & MOVESTATE_STOOD_ON_OBJ) && p->unk28 == (u32)s) {
      p->unk28 = 0;
      p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    }
  }

  return TRUE;
}

/** TaskDestructor_RunWheel, 0x0808EDBC: the wheel gone, its tiles given back. */
void TaskDestructor_RunWheel(struct Task *t) {
  struct RunWheel *wheel = TASK_DATA(t);
  VramFree(wheel->s.graphics.dest);
}
