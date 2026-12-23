// The swinging platforms: a platform that swings to and fro along a line, across or up and down, as far as its
// entity says, with the sprite of its zone, square or long. It carries whoever stands on it, pushes whoever is beside
// it, and crushes a character it pushes into a wall or the ceiling. And the small barrel of doom, a platform that
// bobs up and down under the weight of whoever lands on it.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "platform_square.h"

/** A box around a place, by how far each side is from it, as the solid checks take a character's body. */
struct Box {
  s8 left, top, right, bottom;
};

extern const s16 gSineTable[];

s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
s32 GetTileWidthAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void VramFree(void *addr);
s32 Div(s32 num, s32 denom);

#define SIN(angle) (gSineTable[(angle)])
#define gStageTime gUnknown_03005120

/** The platform's task: its entity, its sprite, how far it has swung each way, how fast it swings across and up and
 *  down, where in its swing it starts, a bit for each character standing on it, and whether it is long. */
struct PlatformSquare {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 qUnk3C;
  /* 0x40 */ s32 qOffsetX;
  /* 0x44 */ s32 qOffsetY;
  /* 0x48 */ u16 phase;
  /* 0x4A */ s16 speedX;
  /* 0x4C */ s16 speedY;
  /* 0x4E */ u8 stoodOn;
  /* 0x4F */ u8 unk4F;
  /* 0x50 */ u8 isLong;
};

// the zones whose platforms have a sprite of their own, and the levels of the Chao hunts that take one of them
#define ZONE_3 2
#define ZONE_4 3
#define ZONE_5 4
#define ZONE_6 5
#define LEVEL_CHAO_HUNT_C 16
#define LEVEL_CHAO_HUNT_D 17
// each zone's platform sprites, and how many tiles each takes
#define ANIM_PLATFORM_SQU_3 494
#define ANIM_PLATFORM_SQU_4 524
#define ANIM_PLATFORM_LONG_V_5 536
#define ANIM_PLATFORM_LONG_H_5 537
#define ANIM_PLATFORM_SQU_6_1 518
#define ANIM_PLATFORM_LONG_6_1 519
#define ANIM_PLATFORM_SQU_6_2 599
#define ANIM_PLATFORM_LONG_6_2 600
#define TILES_PLATFORM_SQU 36
#define TILES_PLATFORM_LONG 40
// how fast it swings along its line, and half a swing, where one that starts the other way starts
#define SWING_SPEED 4
#define HALF_SWING 0x80
// a character's state: in the air, standing on an object, pushing, dead, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_20 0x20
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
// what the solid check says of a character: on its top, under it, at its left and at its right
#define SOLID_ON_TOP 0x8
#define SOLID_UNDER 0x10000
#define SOLID_AT_LEFT 0x20000
#define SOLID_AT_RIGHT 0x40000
#define SOLID_SIDES 0x170000
// the poses: walking, curled up, and flying or gliding
#define CHARSTATE_WALK_A 4
#define CHARSTATE_SPINATTACK 5
#define CHARSTATE_14 14
#define CHARACTER_AMY 3
// the buttons a character holds
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
#define DPAD_DOWN 0x80
#define BUTTON_JUMP gUnknown_030060E0[0]
#define BUTTON_ATTACK gUnknown_030060E0[1]
// the small barrel of doom's sprite and its tiles
#define ANIM_BARREL_OF_DOOM_MINI 493
#define TILES_BARREL_OF_DOOM_MINI 20
// how much the barrel's speed changes each frame it's away from its place, in 256ths of a pixel, and what's left of it
// each frame, in ten thousandths
#define BARREL_PULL 48
#define BARREL_KEEP 9900
// how fast Amy's hammer jump throws her off it, and how fast a jump off it is, before the barrel's own speed
#define BARREL_AMY_JUMP (-0x600)
#define BARREL_JUMP (-0x400)

/** The character's box curled up, 6 pixels wide and 9 high from its middle. */
#define CURL_UP(p)            \
  {                           \
    PlayerSetHeight((p), 9);  \
    (p)->unkE = 6;            \
    (p)->unkF = 9;            \
  }

/** The body of a character, a little narrower than its box at the top and the bottom, and 5 pixels wider each side. */
#define BODY_BOX(p) { -((p).unkE + 5), (1 - (p).unkF), +((p).unkE + 5), ((p).unkF - 1) }

/** CreateEntity_Platform_Square, 0x0807CE98: the task of a swinging platform, for its entity. Its entity's third and
 *  fourth numbers are how far it swings across and up and down: it swings the longer way, starting the other way when
 *  that way's own number, the first or the second, is below zero, and the other of them says whether it is long. Its
 *  sprite is its zone's. */
void CreateEntity_Platform_Square(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  u8 zone = gCurrentLevel >> 1;
  struct Task *t = TaskCreate(CODE(Task_Platform_Square), sizeof(struct PlatformSquare), 0x2000, 0,
                              CODE(TaskDestructor_Platform_Square));
  struct PlatformSquare *platform = TASK_DATA(t);
  struct Sprite *s = &platform->s;

  platform->base.regionX = regionX;
  platform->base.regionY = regionY;
  platform->base.me = me;
  platform->base.meX = me->x;
  platform->base.id = id;

  platform->qOffsetX = 0;
  platform->qOffsetY = 0;
  platform->unk4F = 0;
  platform->stoodOn = 0;

  if (me->d[2] > me->d[3]) {
    // across
    if ((s8)me->d[0] >= 0) {
      platform->speedX = SWING_SPEED;
      platform->phase = 0;
      platform->speedY = 0;
    } else {
      platform->speedX = SWING_SPEED;
      platform->phase = HALF_SWING;
      platform->speedY = 0;
    }
    platform->isLong = (s8)me->d[1];
  } else {
    // up and down
    if ((s8)me->d[1] >= 0) {
      platform->speedX = 0;
      platform->speedY = SWING_SPEED;
      platform->phase = 0;
    } else {
      platform->speedX = 0;
      platform->speedY = SWING_SPEED;
      platform->phase = HALF_SWING;
    }
    platform->isLong = (s8)me->d[0];
  }

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  if ((zone == ZONE_3) || (gCurrentLevel == LEVEL_CHAO_HUNT_C)) {
    s->graphics.dest = VramMalloc(TILES_PLATFORM_SQU);
    s->graphics.anim = ANIM_PLATFORM_SQU_3;
    s->variant = 0;
  } else if ((zone == ZONE_6) || (gCurrentLevel == LEVEL_CHAO_HUNT_D)) {
    if (((gCurrentLevel & 0x1) != 0) || (gCurrentLevel == LEVEL_CHAO_HUNT_D)) {
      // act 2
      if (platform->isLong) {
        s->graphics.dest = VramMalloc(TILES_PLATFORM_LONG);
        s->graphics.anim = ANIM_PLATFORM_LONG_6_2;
        s->variant = 0;
      } else {
        s->graphics.dest = VramMalloc(TILES_PLATFORM_SQU);
        s->graphics.anim = ANIM_PLATFORM_SQU_6_2;
        s->variant = 0;
      }
    } else {
      // act 1
      if (platform->isLong) {
        s->graphics.dest = VramMalloc(TILES_PLATFORM_LONG);
        s->graphics.anim = ANIM_PLATFORM_LONG_6_1;
        s->variant = 0;
      } else {
        s->graphics.dest = VramMalloc(TILES_PLATFORM_SQU);
        s->graphics.anim = ANIM_PLATFORM_SQU_6_1;
        s->variant = 0;
      }
    }
  } else if (zone == ZONE_5) {
    if (platform->isLong) {
      s->graphics.dest = VramMalloc(TILES_PLATFORM_LONG);
      s->graphics.anim = ANIM_PLATFORM_LONG_H_5;
      s->variant = 0;
    } else {
      s->graphics.dest = VramMalloc(TILES_PLATFORM_LONG);
      s->graphics.anim = ANIM_PLATFORM_LONG_V_5;
      s->variant = 0;
    }
  } else if (zone == ZONE_4) {
    s->graphics.dest = VramMalloc(TILES_PLATFORM_SQU);
    s->graphics.anim = ANIM_PLATFORM_SQU_4;
    s->variant = 0;
  } else {
    s->graphics.dest = VramMalloc(TILES_PLATFORM_SQU);
    s->graphics.anim = ANIM_PLATFORM_SQU_3;
    s->variant = 0;
  }

  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_Platform_Square, 0x0807D0F0 to 0x0807DFE6: a frame of the swinging platform. It moves along its sine as the
 *  stage's time goes on. A character standing on it is carried by as much, a pixel down so they stay on it, kept out
 *  of the walls it carries them into, and crushed when a platform that swings up and down carries them into the
 *  ceiling, or else, once off it, no longer stands on it. Any other character is solid against it: one pushed by it
 *  into a wall, or under one that swings up and down into the ground, is crushed, and one beside it can push against
 *  it from the ground; one that flies into it stops flying. Then a character above it, not rising, lands on it. It
 *  goes when far off, and otherwise is drawn. */
void Task_Platform_Square(void) {
  struct Sprite *s;
  s16 worldX, worldY;
  struct PlatformSquare *platform;
  struct MapEntity *me;
  s16 screenX, screenY;
  s32 prevX;
  s32 i;
  s32 movedX = 0;
  s32 movedY = 0;
  s32 coll = 0;
  s32 prevY;
  s32 res, nearest, moved;

  platform = TASK_DATA(gCurTask);
  s = &platform->s;
  me = platform->base.me;

  if (platform->speedX != 0) {
    s32 prev = platform->qOffsetX;
    s32 reach = me->d[2] << 11;
    s32 now;

    now = (reach * SIN((platform->speedX * ((gStageTime + platform->phase) & 0xFF)) & 0x3FF)) >> 14;
    platform->qOffsetX = now;
    prev = moved = now -= prev;
    movedX = prev;
  }

  if (platform->speedY != 0) {
    s32 prev = platform->qOffsetY;
    s32 reach = me->d[3] << 11;
    s32 now;

    now = (reach * SIN((platform->speedY * ((gStageTime + platform->phase) & 0xFF)) & 0x3FF)) >> 14;
    platform->qOffsetY = now;
    prev = moved = now -= prev;
    movedY = prev;
  }

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = screenX = worldX - gStageCamera.x + (platform->qOffsetX >> 8);
  s->y = screenY = worldY - gStageCamera.y + (platform->qOffsetY >> 8);

  i = 0;
  do {
    if (PLAYER_AT(i).moveState & MOVESTATE_DEAD) {
      continue;
    }

    if (PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE) {
      continue;
    }

    prevX = PLAYER_AT(i).x;

    if ((platform->stoodOn >> i) & 1) {
      // carried along, kept a pixel into its top
      PLAYER_AT(i).x += movedX;
      PLAYER_AT(i).y += movedY + 0x100;

      // out of the wall it's carried into, at its feet or its head, whichever is further in
      if (movedX > 0) {
        nearest = PlayerSensorCast((PLAYER_AT(i).x >> 8) + (PLAYER_AT(i).unkE + 2), PLAYER_AT(i).y >> 8,
                                   PLAYER_AT(i).unk27, +8, NULL, CODE(GetTileWidthAndRotation));

        res = PlayerSensorCast((PLAYER_AT(i).x >> 8) + (PLAYER_AT(i).unkE + 2),
                               (PLAYER_AT(i).y >> 8) - PLAYER_AT(i).unkF, PLAYER_AT(i).unk27, +8, NULL,
                               CODE(GetTileWidthAndRotation));

        if (res > nearest) {
          res = nearest;
        }

        if (res < 0) {
          PLAYER_AT(i).x += res << 8;
        }
      } else {
        nearest = PlayerSensorCast((PLAYER_AT(i).x >> 8) - (PLAYER_AT(i).unkE + 2), PLAYER_AT(i).y >> 8,
                                   PLAYER_AT(i).unk27, -8, NULL, CODE(GetTileWidthAndRotation));

        res = PlayerSensorCast((PLAYER_AT(i).x >> 8) - (PLAYER_AT(i).unkE + 2),
                               (PLAYER_AT(i).y >> 8) - PLAYER_AT(i).unkF, PLAYER_AT(i).unk27, -8, NULL,
                               CODE(GetTileWidthAndRotation));

        if (res > nearest) {
          res = nearest;
        }

        if (res < 0) {
          PLAYER_AT(i).x -= res << 8;
        }
      }

      // the ceiling over either side of its head
      nearest = PlayerSensorCast((PLAYER_AT(i).y >> 8) - PLAYER_AT(i).unkF, (PLAYER_AT(i).x >> 8) - PLAYER_AT(i).unkE,
                                 PLAYER_AT(i).unk27, -8, NULL, CODE(GetTileHeightAndRotation));

      res = PlayerSensorCast((PLAYER_AT(i).y >> 8) - PLAYER_AT(i).unkF, (PLAYER_AT(i).x >> 8) + PLAYER_AT(i).unkE,
                             PLAYER_AT(i).unk27, -8, NULL, CODE(GetTileHeightAndRotation));

      if (res > nearest) {
        res = nearest;
      }

      if (res < 0) {
        // carried up into it: crushed
        if (platform->speedY != 0) {
          PLAYER_AT(i).x = prevX;
          PLAYER_AT(i).moveState &= ~MOVESTATE_20;
          PLAYER_AT(i).moveState |= MOVESTATE_DEAD;
          PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
        }
      } else {
        if (!Coll_Player_Entity_Intersection(s, worldX + (platform->qOffsetX >> 8),
                                             worldY + (platform->qOffsetY >> 8), &PLAYER_AT(i))) {
          platform->stoodOn &= ~(1 << i);
        }
      }
    } else {
      s8 body[4] = BODY_BOX(PLAYER_AT(i));

      prevX = PLAYER_AT(i).x;
      prevY = PLAYER_AT(i).y;

      nearest = PlayerSensorCast((PLAYER_AT(i).y >> 8) - PLAYER_AT(i).unkF, (PLAYER_AT(i).x >> 8) - PLAYER_AT(i).unkE,
                                 PLAYER_AT(i).unk27, -8, NULL, CODE(GetTileHeightAndRotation));

      res = PlayerSensorCast((PLAYER_AT(i).y >> 8) - PLAYER_AT(i).unkF, (PLAYER_AT(i).x >> 8) + PLAYER_AT(i).unkE,
                             PLAYER_AT(i).unk27, -8, NULL, CODE(GetTileHeightAndRotation));

      if (res > nearest) {
        res = nearest;
      }

      // under the ceiling, only kept out of its sides; otherwise solid all round
      if (res < 0) {
        sub_807E914(s, worldX + (platform->qOffsetX >> 8), worldY + (platform->qOffsetY >> 8), (struct Box *)&body,
                    &PLAYER_AT(i));
      } else {
        coll = sub_80096B0(s, worldX + (platform->qOffsetX >> 8), worldY + (platform->qOffsetY >> 8),
                           &PLAYER_AT(i));
      }

      if (coll & SOLID_SIDES) {
        platform->unk4F |= 1 << i;

        if (coll & SOLID_AT_RIGHT) {
          if (platform->speedX != 0) {
            res = PlayerSensorCast((PLAYER_AT(i).x >> 8) + PLAYER_AT(i).unkE, PLAYER_AT(i).y >> 8,
                                   PLAYER_AT(i).unk27, +8, NULL, CODE(GetTileWidthAndRotation));

            if (res <= 0) {
              // pushed into a wall: crushed
              PLAYER_AT(i).moveState &= ~MOVESTATE_20;
              PLAYER_AT(i).moveState |= MOVESTATE_DEAD;
              PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
            } else {
              if (PLAYER_AT(i).unk38 & DPAD_LEFT) {
                if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
                  PLAYER_AT(i).x -= 0x100;
                  PLAYER_AT(i).moveState |= MOVESTATE_20;
                }
              }
            }
          }
        } else if (coll & SOLID_AT_LEFT) {
          if (platform->speedX != 0) {
            res = PlayerSensorCast((PLAYER_AT(i).x >> 8) - PLAYER_AT(i).unkE, PLAYER_AT(i).y >> 8,
                                   PLAYER_AT(i).unk27, -8, NULL, CODE(GetTileWidthAndRotation));

            if (res < 0) {
              // pushed into a wall: crushed
              PLAYER_AT(i).moveState &= ~MOVESTATE_20;
              PLAYER_AT(i).moveState |= MOVESTATE_DEAD;
              PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
            } else {
              if (PLAYER_AT(i).unk38 & DPAD_RIGHT) {
                if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
                  PLAYER_AT(i).x += 0x100;
                  PLAYER_AT(i).moveState |= MOVESTATE_20;
                }
              }
            }
          }
        } else if (coll & SOLID_UNDER) {
          PLAYER_AT(i).x = prevX;

          if (platform->speedY != 0) {
            // the ground under either side of its feet
            nearest = PlayerSensorCast((PLAYER_AT(i).y >> 8) + PLAYER_AT(i).unkF,
                                       (PLAYER_AT(i).x >> 8) - PLAYER_AT(i).unkE, PLAYER_AT(i).unk27, +8, NULL,
                                       CODE(GetTileHeightAndRotation));

            res = PlayerSensorCast((PLAYER_AT(i).y >> 8) + PLAYER_AT(i).unkF,
                                   (PLAYER_AT(i).x >> 8) + PLAYER_AT(i).unkE, PLAYER_AT(i).unk27, +8, NULL,
                                   CODE(GetTileHeightAndRotation));

            if (res > nearest) {
              res = nearest;
            }

            if (res <= 0) {
              s32 bottom = worldY + (platform->qOffsetY >> 8) + s->hitboxes[0].bottom;

              // pressed down onto the ground: crushed
              if (bottom < (PLAYER_AT(i).y >> 8)) {
                PLAYER_AT(i).x = prevX;
                PLAYER_AT(i).y = prevY;
                PLAYER_AT(i).moveState &= ~MOVESTATE_20;
                PLAYER_AT(i).moveState |= MOVESTATE_DEAD;
                PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
              }
            }
          }
        } else if (platform->speedY != 0) {
          nearest = PlayerSensorCast((PLAYER_AT(i).y >> 8) - PLAYER_AT(i).unkF,
                                     (PLAYER_AT(i).x >> 8) - PLAYER_AT(i).unkE, PLAYER_AT(i).unk27, -8, NULL,
                                     CODE(GetTileHeightAndRotation));

          res = PlayerSensorCast((PLAYER_AT(i).y >> 8) - PLAYER_AT(i).unkF,
                                 (PLAYER_AT(i).x >> 8) + PLAYER_AT(i).unkE, PLAYER_AT(i).unk27, -8, NULL,
                                 CODE(GetTileHeightAndRotation));

          if (res > nearest) {
            res = nearest;
          }

          if (res < 0) {
            s32 bottom = worldY + (platform->qOffsetY >> 8) + s->hitboxes[0].bottom;

            if (bottom < (PLAYER_AT(i).y >> 8)) {
              PLAYER_AT(i).x = prevX;
              PLAYER_AT(i).y = prevY;
              PLAYER_AT(i).moveState &= ~MOVESTATE_20;
              PLAYER_AT(i).moveState |= MOVESTATE_DEAD;
              PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
            }
          }
        }
      } else {
        // flown into its side: no longer flying, walking or curled up
        if ((platform->unk4F >> i) & 1) {
          if ((s8)PLAYER_AT(i).unk40 == CHARSTATE_14) {
            platform->unk4F &= ~(1 << i);
            PLAYER_AT(i).speedGroundX = 0;

            Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
            PLAYER_AT(i).moveState &= ~MOVESTATE_20;

            if ((s8)PLAYER_AT(i).unk40 == CHARSTATE_14) {
              if (PLAYER_AT(i).character != CHARACTER_AMY) {
                if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
                  PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
                } else {
                  PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
                }
              } else {
                if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
                  PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
                } else {
                  PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
                }
              }
            }
          }
        }
      }
    }

    // landing on its top
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (PLAYER_AT(i).speedAirY >= 0) {
        if (worldY + (platform->qOffsetY >> 8) > (PLAYER_AT(i).y >> 8)) {
          s8 body[4] = BODY_BOX(PLAYER_AT(i));

          sub_807E914(s, worldX + (platform->qOffsetX >> 8), worldY + (platform->qOffsetY >> 8),
                      (struct Box *)&body[0], &PLAYER_AT(i));

          prevX = PLAYER_AT(i).x;

          coll = sub_80096B0(s, worldX + (platform->qOffsetX >> 8), worldY + (platform->qOffsetY >> 8),
                             &PLAYER_AT(i));

          if (coll & SOLID_ON_TOP) {
            platform->stoodOn |= 1 << i;
            PLAYER_AT(i).y += 0x100;
          } else if (coll & SOLID_UNDER) {
            PLAYER_AT(i).x = prevX;
          }
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** CreateEntity_BarrelOfDoomMini, 0x0807E090: the task of a small barrel of doom, for its entity, still at its place,
 *  and its sprite. */
void CreateEntity_BarrelOfDoomMini(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_BarrelOfDoomMini), sizeof(struct PlatformSquare), 0x2000, 0,
                              CODE(TaskDestructor_Platform_Square));
  struct PlatformSquare *platform = TASK_DATA(t);
  struct Sprite *s = &platform->s;

  platform->base.regionX = regionX;
  platform->base.regionY = regionY;
  platform->base.me = me;
  platform->base.meX = me->x;
  platform->base.id = id;

  platform->qOffsetX = 0;
  platform->qOffsetY = 0;
  platform->stoodOn = 0;
  platform->qUnk3C = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);

  s->graphics.dest = VramMalloc(TILES_BARREL_OF_DOOM_MINI);
  s->graphics.anim = ANIM_BARREL_OF_DOOM_MINI;
  s->variant = 0;

  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

// The barrel keeps each character's falling speed in two words on the stack, and its loop goes on for as many
// characters as the act says, so past the two the original's stores go on up its stack: over the entity's pointer it
// keeps at 8, its place across and down at 12 and 16, 16 bits up, and, at 20, how far in the next speed goes, after
// which they go wherever the speed kept there sends them, and the original goes on with what they left. So outside the
// console's compiler each is kept where the original keeps it, 0x38 bytes under where the stack pointer was as it was
// called, under its eight pushes, and stored and read back where the original stores and reads it (kit/gba/c/stack.h).
#ifdef MATCHING
#define BARREL_LOCALS s32 speedsY[2];
#define BARREL_PLACE(me, worldX, worldY)
#define BARREL_SPEED_KEEP(i, speed) (speedsY[i] = (speed))
#define BARREL_SPEED(i) (speedsY[i])
#define BARREL_NEXT_SPEED()
#define BARREL_X worldX
#define BARREL_Y worldY
#define BARREL_GONE(me, initialX) SET_MAP_ENTITY_NOT_INITIALIZED(me, initialX)
#else
#include "stack.h"
void console_store16(u32 at, u16 value);
u16 console_load16(u32 at);

/** A word stored at an address of the console's as its processor stores one, at the word the address is in. */
static void barrel_store32(u32 at, u32 value) {
  at &= ~3u;
  console_store16(at, (u16)value);
  console_store16(at + 2, (u16)(value >> 16));
}

/** A word loaded the same way, turned so the address's own byte comes first, as its processor turns one. */
static u32 barrel_load32(u32 at) {
  u32 word = console_load16(at & ~3u) | (u32)console_load16((at & ~3u) + 2) << 16, by = (at & 3) * 8;
  return by ? word >> by | word << (32 - by) : word;
}

#define BARREL_LOCALS u32 frame = (u32)gba_stack_asm_sp(-0x38);
#define BARREL_PLACE(me, worldX, worldY)               \
  {                                                    \
    barrel_store32(frame + 8, (u32)(me));              \
    barrel_store32(frame + 12, (u32)(worldX) << 16);   \
    barrel_store32(frame + 16, (u32)(worldY) << 16);   \
    barrel_store32(frame + 20, 0);                     \
  }
#define BARREL_SPEED_KEEP(i, speed) barrel_store32(frame + barrel_load32(frame + 20), (u32)(s32)(speed))
#define BARREL_SPEED(i) ((s32)barrel_load32(frame + barrel_load32(frame + 20)))
#define BARREL_NEXT_SPEED() barrel_store32(frame + 20, barrel_load32(frame + 20) + 4)
#define BARREL_X ((s16)((s32)barrel_load32(frame + 12) >> 16))
#define BARREL_Y ((s16)((s32)barrel_load32(frame + 16) >> 16))
// a speed kept over the entity's pointer is no address of the console's memory, and a store there reaches nothing
#define BARREL_GONE(me, initialX)                                               \
  {                                                                             \
    u32 at_ = barrel_load32(frame + 8);                                         \
    if (at_ + 0x8000u >= 0x10000u)                                              \
      SET_MAP_ENTITY_NOT_INITIALIZED((struct MapEntity *)(uintptr_t)at_, initialX); \
  }
#endif

/** Task_BarrelOfDoomMini, 0x0807E190: a frame of the small barrel of doom. Away from its place it's pulled back, a
 *  little faster each frame. A character standing on it rides it, and can jump off, as fast as it rises, or, holding
 *  down, curl up on it, or, as Amy, jump off with her hammer or just drop through; one that lands on it pushes it down
 *  by six tenths of their fall. Its speed then loses a hundredth, and stops near its place, and it moves by it. It goes
 *  when far off, and otherwise is drawn. */
void Task_BarrelOfDoomMini(void) {
  struct PlatformSquare *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  struct MapEntity *me = platform->base.me;
  s16 worldX, worldY;
  s32 i;
  BARREL_LOCALS

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  if (platform->qOffsetY != 0) {
    if (platform->qOffsetY < 0) {
      platform->qUnk3C += BARREL_PULL;
    } else {
      platform->qUnk3C -= BARREL_PULL;
    }
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + (platform->qOffsetY >> 8);

  i = 0;
  BARREL_PLACE(me, worldX, worldY);
  do {
    BARREL_SPEED_KEEP(i, PLAYER_AT(i).speedAirY);

    if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && (PLAYER_AT(i).unk28 == (u32)s)) {
      PLAYER_AT(i).speedAirY = 0;
      PLAYER_AT(i).y += platform->qUnk3C;

      if ((PLAYER_AT(i).unk3A & BUTTON_ATTACK) && (PLAYER_AT(i).unk38 & DPAD_DOWN)) {
        // Amy's hammer jump off it
        if (PLAYER_AT(i).character == CHARACTER_AMY) {
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          PLAYER_AT(i).speedAirY = BARREL_AMY_JUMP;
        }
      } else if ((PLAYER_AT(i).unk3A & BUTTON_JUMP) && (PLAYER_AT(i).unk38 & DPAD_DOWN)) {
        // curled up on it, or Amy dropping through
        if (PLAYER_AT(i).character != CHARACTER_AMY) {
          CURL_UP(&PLAYER_AT(i));
        } else {
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        }
      } else {
        if (PLAYER_AT(i).unk3A & BUTTON_JUMP) {
          PLAYER_AT(i).speedAirY = (platform->qUnk3C >> 1) + BARREL_JUMP;
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        } else {
          // still on it, 8 pixels lower
          PLAYER_AT(i).y += 0x800;
          PLAYER_AT(i).speedAirY = 1;

          if (!Coll_Player_PlatformCrumbling(s, BARREL_X + (platform->qOffsetX >> 8),
                                             BARREL_Y + (platform->qOffsetY >> 8), &PLAYER_AT(i))) {
            PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
            PLAYER_AT(i).y -= 0x800;
          }

          PLAYER_AT(i).speedAirY = 0;
        }
      }
    } else {
      if (Coll_Player_PlatformCrumbling(s, BARREL_X + (platform->qOffsetX >> 8), BARREL_Y + (platform->qOffsetY >> 8),
                                        &PLAYER_AT(i))
          & SOLID_ON_TOP) {
        platform->qUnk3C += Div(BARREL_SPEED(i) * 6, 10);
      }
    }
    BARREL_NEXT_SPEED();
  } while (++i < (s8)gUnknown_03005088);

  platform->qUnk3C = Div(platform->qUnk3C * BARREL_KEEP, 10000);

  if ((platform->qUnk3C > -BARREL_PULL && platform->qUnk3C < +BARREL_PULL)
      && ((platform->qOffsetY > -0x300)) && ((platform->qOffsetY < +0x300))) {
    platform->qUnk3C = 0;
  }

  platform->qOffsetY += platform->qUnk3C;

  if (IS_OUT_OF_DISPLAY_RANGE(BARREL_X, BARREL_Y) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    BARREL_GONE(me, platform->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** sub_807E914, 0x0807E61C: a character whose body, a box around them, meets the platform's sprite at a place, and is
 *  lower than a little into its top, put beside its left side when they're near it, or its right, and taken out of
 *  the ground and the ceiling there, no longer pushing or standing on anything. It answers whether they were. */
bool32 sub_807E914(struct Sprite *s, s32 worldX, s32 worldY, struct Box *box, struct StagePlayer *p) {
  if (((worldX + s->hitboxes[0].left <= (p->x >> 8) + box->left
        && worldX + s->hitboxes[0].left + (s->hitboxes[0].right - s->hitboxes[0].left) >= (p->x >> 8) + box->left)
       || (worldX + s->hitboxes[0].left >= (p->x >> 8) + box->left
           && (p->x >> 8) + box->left + (box->right - box->left) >= worldX + s->hitboxes[0].left))
      && ((worldY + s->hitboxes[0].top <= (p->y >> 8) + box->top
           && worldY + s->hitboxes[0].top + (s->hitboxes[0].bottom - s->hitboxes[0].top) >= (p->y >> 8) + box->top)
          || (worldY + s->hitboxes[0].top >= (p->y >> 8) + box->top
              && (p->y >> 8) + box->top + (box->bottom - box->top) >= worldY + s->hitboxes[0].top))) {
    s32 playerY = p->y >> 8;
    s32 res;

    if (playerY > (worldY + s->hitboxes[0].top - box->bottom + 2)) {
      // how near its left side, and then its right, counts as beside it
      s32 beside = (worldX + s->hitboxes[0].left - box->right) + 8;
      s32 playerX = p->x >> 8;
      s32 qPlayerX;

      if (playerX <= beside) {
        // beside its left side
        p->x = qPlayerX = (worldX + s->hitboxes[0].left - box->right) << 8;

        res = PlayerSensorCast(playerY + 9, p->x >> 8, p->unk27, +8, NULL, CODE(GetTileHeightAndRotation));

        if (res < 0) {
          p->y += res << 8;
        }

        res = PlayerSensorCast(p->y >> 8, p->x >> 8, p->unk27, -8, NULL, CODE(GetTileHeightAndRotation));

        if (res < 0) {
          p->y += res << 8;
        }

        p->moveState &= ~MOVESTATE_20;
        p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;

        return TRUE;
      } else if (playerX >= (beside = (worldX + s->hitboxes[0].right - box->left) - 7)) {
        // beside its right side
        qPlayerX = (worldX + s->hitboxes[0].right - box->left) + 1;
        p->x = qPlayerX << 8;

        res = PlayerSensorCast(playerY + 9, p->x >> 8, p->unk27, +8, NULL, CODE(GetTileHeightAndRotation));

        if (res < 0) {
          p->y += res << 8;
        }

        res = PlayerSensorCast(p->y >> 8, p->x >> 8, p->unk27, -8, NULL, CODE(GetTileHeightAndRotation));

        if (res < 0) {
          p->y += res << 8;
        }

        p->moveState &= ~MOVESTATE_20;
        p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;

        return TRUE;
      }
    }
  }

  return FALSE;
}

/** TaskDestructor_Platform_Square, 0x0807E778: a platform or a small barrel of doom gone, its tiles given back. */
void TaskDestructor_Platform_Square(struct Task *t) {
  struct PlatformSquare *platform = TASK_DATA(t);
  VramFree(platform->s.graphics.dest);
}
