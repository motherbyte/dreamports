// The spiked platforms: a solid block with spikes on its top or its bottom that swings to and fro with the stage's
// time, across or up and down, as a thin platform does. Its spikes hurt whoever lands on them or hits them from
// below, its other face carries whoever stands on it, and a character it squeezes into a wall or a ceiling dies on
// the spot. Casino Paradise's look their own, with their spikes always up.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "platform_spiked.h"

// its sprites and their tiles: Casino Paradise's, and elsewhere one with its spikes up and one with them down
#define TILES_PLATFORM_SPIKED_CASINO 20
#define ANIM_PLATFORM_SPIKED_CASINO 0x209
#define TILES_PLATFORM_SPIKED 36
#define ANIM_PLATFORM_SPIKED_UP 0x21A
#define ANIM_PLATFORM_SPIKED_DOWN 0x21B
// Casino Paradise, by its number counted from 0, and Chao Hunt C, which takes its platforms
#define ZONE_CASINO_PARADISE 2
#define LEVEL_CHAO_HUNT_C 16
// what the solid check says of a character: standing on it, under it, and against its left or right side
#define SOLID_ON_TOP 0x8
#define SOLID_UNDER 0x10000
#define SOLID_AT_LEFT 0x20000
#define SOLID_AT_RIGHT 0x40000
#define SOLID_BESIDE_OR_UNDER (SOLID_UNDER | SOLID_AT_LEFT | SOLID_AT_RIGHT)
// a player's state: in the air, standing on an object, pushing, dead, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_PUSHING 0x20
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
// a character's pose: walking, curled up, Amy's curled up, and flying or boosting
#define CHARSTATE_WALK_A 4
#define CHARSTATE_SPINATTACK 5
#define CHARSTATE_14 14
#define CHARSTATE_85 85
#define CHARACTER_AMY 3
// the pad's left and right
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
// the frames in the stage so far
#define gStageTime gUnknown_03005120

/** The platform's task: its entity and sprite, how far it has swung from its place across and down, in 256ths of a
 *  pixel, how fast it swings each way (4, or 0 the way it doesn't), where its swing starts, a bit for each character
 *  it carries on its top and for each it has met from the side or below, and whether its spikes point up. */
struct PlatformSpiked {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 qOffsetX;
  /* 0x40 */ s32 qOffsetY;
  /* 0x44 */ s32 rateX;
  /* 0x48 */ s32 rateY;
  /* 0x4C */ u16 phase;
  /* 0x4E */ u8 carried;
  /* 0x4F */ u8 met;
  /* 0x50 */ u8 spikesUp;
};

/** A box around a place: how far it reaches left, up, right and down. */
struct Rect8 {
  /* 0x00 */ s8 left;
  /* 0x01 */ s8 top;
  /* 0x02 */ s8 right;
  /* 0x03 */ s8 bottom;
};

/** How high the ground is in a tile's column or row, and which way it turns: GetTileHeightAndRotation and its kin. */
typedef s32 (*SensorFunc)(s32 pos, s32 other, u32 layer, u8 *outRotation);

extern const s16 gSineTable[];

u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_DamagePlayer(struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32));
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer);
s32 sub_803FC64(s32 x, s32 y, s32 layer);
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation, SensorFunc func);
s32 GetTileHeightAndRotation(s32 y, s32 x, u32 layerAndFlags, u8 *outRotation);
void VramFree(void *addr);

#define SIN(angle) (gSineTable[(angle)])

/** Whether two boxes, each around its place, touch or overlap. */
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

/** CreateEntity_Platform_Spiked, 0x0807F694: the platform's task for its entity on the map, swinging across when its
 *  third number is the larger and up and down otherwise, half a swing on when the first (or second) number is below
 *  0, and its sprite: Casino Paradise's and Chao Hunt C's, or one with its spikes up for a first number of 0 and down
 *  for any other. */
void CreateEntity_Platform_Spiked(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Platform_Spiked), sizeof(struct PlatformSpiked), 0x2000, 0,
                              CODE(TaskDestructor_Platform_Spiked));
  struct PlatformSpiked *platform = TASK_DATA(t);
  struct Sprite *s = &platform->s;

  platform->base.regionX = regionX;
  platform->base.regionY = regionY;
  platform->base.me = me;
  platform->base.meX = me->x;
  platform->base.id = id;

  platform->qOffsetX = 0;
  platform->qOffsetY = 0;
  platform->met = 0;
  platform->carried = 0;

  if (me->d[2] > me->d[3]) {
    if ((s8)me->d[0] >= 0) {
      platform->rateX = 4;
      platform->phase = 0;
      platform->rateY = 0;
    } else {
      platform->rateX = 4;
      platform->phase = 0x80;
      platform->rateY = 0;
    }
  } else {
    if ((s8)me->d[1] >= 0) {
      platform->rateX = 0;
      platform->rateY = 4;
      platform->phase = 0;
    } else {
      platform->rateX = 0;
      platform->rateY = 4;
      platform->phase = 0x80;
    }
  }

  // the sprite's place is where it is in the stage, until its task puts it on the screen
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  if (((gCurrentLevel >> 1) == ZONE_CASINO_PARADISE) || (gCurrentLevel == LEVEL_CHAO_HUNT_C)) {
    s->graphics.dest = VramMalloc(TILES_PLATFORM_SPIKED_CASINO);
    s->graphics.anim = ANIM_PLATFORM_SPIKED_CASINO;
    s->variant = 0;
    platform->spikesUp = 1;
  } else {
    if ((s8)me->d[0] == 0) {
      s->graphics.dest = VramMalloc(TILES_PLATFORM_SPIKED);
      s->graphics.anim = ANIM_PLATFORM_SPIKED_UP;
      s->variant = 0;
      platform->spikesUp = 1;
    } else {
      s->graphics.dest = VramMalloc(TILES_PLATFORM_SPIKED);
      s->graphics.anim = ANIM_PLATFORM_SPIKED_DOWN;
      s->variant = 0;
      platform->spikesUp = 0;
    }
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

/** Task_Platform_Spiked, 0x0807F834 to 0x08080228: a frame of the platform, moved along its sine as the stage's time
 *  goes on, against each character alive and not held by an object. One it carries moves with it, a pixel down onto
 *  it, and is put back out of a wall on the side it moves them to; under a ceiling while it moves up and down they
 *  die, and once they no longer touch it they're no longer carried. Any other is first put out of its side, then met
 *  as a solid object: one against its side while it moves across is pushed 2 pixels into it by the pad and dies
 *  against a wall, one under it is squeezed to death while it moves up and down unless in the air, and is otherwise
 *  hurt by spikes that point down. One it met who no longer touches it while flying falls, walking or curled up.
 *  Then one alive, not rising and above it, landing on its top, is hurt by spikes that point up, or else carried, 8
 *  pixels down into it. It goes when far off, and is otherwise drawn. */
void Task_Platform_Spiked(void) {
  struct Sprite *s;
  struct PlatformSpiked *platform;
  s16 worldX, worldY;
  struct MapEntity *me;
  s32 qPrevX, qPrevY;
  u32 flags;
  s32 res;
  s32 i;

  s32 movedX = 0;
  s32 movedY = 0;

  platform = TASK_DATA(gCurTask);
  s = &platform->s;
  me = platform->base.me;

  if (platform->rateX != 0) {
#ifdef MATCHING
    register s32 diff asm("r5") = platform->qOffsetX;
#else
    s32 diff = platform->qOffsetX;
#endif
    platform->qOffsetX
        = ((me->d[2] << 11) * SIN(platform->rateX * ((gStageTime + platform->phase) & 0xFF) & 0x3FF)) >> 14;
    diff = platform->qOffsetX - diff;
#ifdef MATCHING
    asm("" ::"r"(diff));
#endif
    movedX = diff;
  }

  if (platform->rateY != 0) {
#ifdef MATCHING
    register s32 diff asm("r5") = platform->qOffsetY;
#else
    s32 diff = platform->qOffsetY;
#endif
    platform->qOffsetY
        = ((me->d[3] << 11) * SIN(platform->rateY * ((gStageTime + platform->phase) & 0xFF) & 0x3FF)) >> 14;
    diff = platform->qOffsetY - diff;
#ifdef MATCHING
    asm("" ::"r"(diff));
#endif
    movedY = diff;
  }

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = worldX - gStageCamera.x + (platform->qOffsetX >> 8);
  s->y = worldY - gStageCamera.y + (platform->qOffsetY >> 8);

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && !(PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE)) {
      qPrevX = PLAYER_AT(i).x;

      if ((platform->carried >> i) & 1) {
        // carried by what it moved, and a pixel down onto it, which its top puts them back from
        PLAYER_AT(i).x += movedX;
        PLAYER_AT(i).y += movedY + 0x100;

        if (movedX > 0) {
          res = sa2__sub_801F100((PLAYER_AT(i).x >> 8) + 4, (PLAYER_AT(i).y >> 8) + 0, PLAYER_AT(i).unk27, +8,
                                 CODE(sub_803FC64));

          if (res < 0) {
            PLAYER_AT(i).x += res << 8;
          }
        } else {
          res = sa2__sub_801F100((PLAYER_AT(i).x >> 8) + 0, (PLAYER_AT(i).y >> 8) + 0, PLAYER_AT(i).unk27, -8,
                                 CODE(sub_803FC64));

          if (res < 0) {
            PLAYER_AT(i).x -= res << 8;
          }
        }

        // a ceiling over them
        res = sa2__sub_801F100((PLAYER_AT(i).y >> 8) - 5, (PLAYER_AT(i).x >> 8) + 0, PLAYER_AT(i).unk27, -8,
                               CODE(sa2__sub_801EC3C));

        if (res < 0) {
          if (platform->rateY != 0) {
            PLAYER_AT(i).x = qPrevX;
            PLAYER_AT(i).moveState &= ~MOVESTATE_PUSHING;
            PLAYER_AT(i).moveState |= MOVESTATE_DEAD;
          }
        } else {
          if (!Coll_Player_Entity_Intersection(s, worldX + (platform->qOffsetX >> 8),
                                               worldY + (platform->qOffsetY >> 8), &PLAYER_AT(i))) {
            platform->carried &= ~(1 << i);
          }
        }
      } else {
        // the character's body: as wide as they are and 5 pixels more each side, and a pixel shorter at each end
        s8 rect[4] = { -(PLAYER_AT(i).unkE + 5), (1 - PLAYER_AT(i).unkF), +(PLAYER_AT(i).unkE + 5),
                       (PLAYER_AT(i).unkF - 1) };

        sub_80805C8(s, worldX + (platform->qOffsetX >> 8), worldY + (platform->qOffsetY >> 8),
                    (struct Rect8 *)&rect[0], &PLAYER_AT(i));

        qPrevX = PLAYER_AT(i).x;
        qPrevY = PLAYER_AT(i).y;

        flags = sub_80096B0(s, worldX + (platform->qOffsetX >> 8), worldY + (platform->qOffsetY >> 8),
                            &PLAYER_AT(i));

        if (flags & SOLID_BESIDE_OR_UNDER) {
          platform->met |= (1 << i);

          if (flags & SOLID_AT_RIGHT) {
            if (platform->rateX != 0) {
              if (gInput & DPAD_LEFT) {
                if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
                  PLAYER_AT(i).x -= 0x200;
                  PLAYER_AT(i).moveState |= MOVESTATE_PUSHING;
                }
              }

              res = sa2__sub_801F100((PLAYER_AT(i).x >> 8) + 0, (PLAYER_AT(i).y >> 8) + 0, PLAYER_AT(i).unk27, -8,
                                     CODE(sub_803FC64));

              if (res < 0) {
                PLAYER_AT(i).moveState &= ~MOVESTATE_PUSHING;
                PLAYER_AT(i).moveState |= MOVESTATE_DEAD;
              }
            }
          } else if (flags & SOLID_AT_LEFT) {
            if (platform->rateX != 0) {
              if (gInput & DPAD_RIGHT) {
                if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
                  PLAYER_AT(i).x += 0x200;
                  PLAYER_AT(i).moveState |= MOVESTATE_PUSHING;
                }
              }

              res = sa2__sub_801F100((PLAYER_AT(i).x >> 8) + 0, (PLAYER_AT(i).y >> 8) + 0, PLAYER_AT(i).unk27, +8,
                                     CODE(sub_803FC64));

              if (res < 0) {
                PLAYER_AT(i).moveState &= ~MOVESTATE_PUSHING;
                PLAYER_AT(i).moveState |= MOVESTATE_DEAD;
              }
            }
          } else {
            // under it
            if (platform->rateY != 0) {
              PLAYER_AT(i).x = qPrevX;

              if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
                PLAYER_AT(i).x = qPrevX;
                PLAYER_AT(i).y = qPrevY;

                PLAYER_AT(i).moveState &= ~MOVESTATE_PUSHING;
                PLAYER_AT(i).moveState |= MOVESTATE_DEAD;
              } else {
                if (!platform->spikesUp) {
                  Coll_DamagePlayer(&PLAYER_AT(i));
                }
              }
            } else {
              if (!platform->spikesUp) {
                Coll_DamagePlayer(&PLAYER_AT(i));
              }
            }
          }
        } else {
          if ((platform->met >> i) & 1) {
            if ((s8)PLAYER_AT(i).unk40 == CHARSTATE_14) {
              platform->met &= ~(1 << i);
              PLAYER_AT(i).speedGroundX = 0;
              Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
              PLAYER_AT(i).moveState &= ~MOVESTATE_PUSHING;

              // the original asks the same for Amy and the others
              if ((s8)PLAYER_AT(i).unk40 == CHARSTATE_14) {
                if (PLAYER_AT(i).character != CHARACTER_AMY) {
                  if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
                    PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
                  } else {
                    if (PLAYER_AT(i).character != CHARACTER_AMY) {
                      PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
                    } else {
                      PLAYER_AT(i).unk40 = CHARSTATE_85;
                    }
                  }
                } else {
                  if (!(PLAYER_AT(i).moveState & MOVESTATE_IN_AIR)) {
                    PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
                  } else {
                    if (PLAYER_AT(i).character != CHARACTER_AMY) {
                      PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
                    } else {
                      PLAYER_AT(i).unk40 = CHARSTATE_85;
                    }
                  }
                }
              }
            }
          }
        }
      }

      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
        if (PLAYER_AT(i).speedAirY >= 0) {
          if (worldY + (platform->qOffsetY >> 8) > (PLAYER_AT(i).y >> 8)) {
            s8 rect[4] = { -(PLAYER_AT(i).unkE + 5), (1 - PLAYER_AT(i).unkF), +(PLAYER_AT(i).unkE + 5),
                           (PLAYER_AT(i).unkF - 1) };
            u32 flags;

            sub_80805C8(s, worldX + (platform->qOffsetX >> 8), worldY + (platform->qOffsetY >> 8),
                        (struct Rect8 *)&rect[0], &PLAYER_AT(i));

            // its top, 8 pixels higher than its box
            flags = sub_80096B0(s, worldX + (platform->qOffsetX >> 8), worldY + (platform->qOffsetY >> 8) - 8,
                                &PLAYER_AT(i));

            if (flags & SOLID_ON_TOP) {
              if (platform->spikesUp) {
                Coll_DamagePlayer(&PLAYER_AT(i));
              } else {
                platform->carried |= (1 << i);
                PLAYER_AT(i).y += 0x800;
              }
            }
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

  DisplaySprite(s);
}

/** sub_80805C8, 0x080802D0: a character whose body box meets the platform's put out at its side, the one they're
 *  within 8 pixels of, and stopped if they were moving into it; then up out of any ground under and over their
 *  middle, no longer pushing or standing on anything. It says whether it put them out; one deeper in it leaves be. */
bool32 sub_80805C8(struct Sprite *s, s32 worldX, s32 worldY, struct Rect8 *rect, struct StagePlayer *p) {
  if (BOXES_TOUCH(worldX, worldY, s->hitboxes[0], p->x >> 8, p->y >> 8, (*rect))) {
    s32 res;
    s32 valX = (worldX + s->hitboxes[0].left - rect->right);
    s32 near = valX + 8;

    if ((p->x >> 8) <= near) {
      p->x = valX << 8;
      if (p->speedAirX > 0) {
        p->speedGroundX = 0;
        p->speedAirX = 0;
      }
    } else {
      s32 valX = (worldX + s->hitboxes[0].right - rect->left);

      if ((p->x >> 8) >= valX - 8) {
        p->x = valX << 8;

        if (p->speedAirX < 0) {
          p->speedGroundX = 0;
          p->speedAirX = 0;
        }
      } else {
        return FALSE;
      }
    }
    res = PlayerSensorCast((p->y >> 8) + 9, p->x >> 8, p->unk27, +8, NULL, CODE(GetTileHeightAndRotation));

    if (res < 0) {
      p->y += res << 8;
    }

    res = PlayerSensorCast(p->y >> 8, p->x >> 8, p->unk27, -8, NULL, CODE(GetTileHeightAndRotation));

    if (res < 0) {
      p->y += res << 8;
    }

    p->moveState &= ~MOVESTATE_PUSHING;
    p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;

    return TRUE;
  }

  return FALSE;
}

/** TaskDestructor_Platform_Spiked, 0x08080424: frees the platform's tiles. */
void TaskDestructor_Platform_Spiked(struct Task *t) {
  struct PlatformSpiked *platform = TASK_DATA(t);
  VramFree(platform->s.graphics.dest);
}
