// The moving spring: a spring on a platform that swings to and fro along a line, across or up and down, as far as
// its entity says. It sends whoever lands on it up, higher off Amy's hammer, is solid from its sides and below, and
// shows itself sprung for a moment after.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/moving_spring.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"
#include "moving_spring.h"

u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_AmyHammer_Spring(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));

extern const s16 gSineTable[];
extern struct PlayerSpriteInfo gUnknown_03005BE0;   // the player's body sprite
extern struct PlayerSpriteInfo gUnknown_03005C30;   // the partner's body sprite

#define SIN(angle) (gSineTable[(angle)])
// the frames in the stage so far, and how many characters the player's game has
#define gStageTime gUnknown_03005120
#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)

/** The body sprite of the player or the partner itself, chosen again at each use, as the original's code does. */
#ifdef MATCHING
#define BODY_SPRITE_AT(i) ((i) != 0 ? gUnknown_03005C30 : gUnknown_03005BE0)
#else
#define BODY_SPRITE_AT(i) (*((i) != 0 ? &gUnknown_03005C30 : &gUnknown_03005BE0))
#endif

// the zones whose spring has a sprite of its own, and the Chao hunt's stage that takes the sixth zone's
#define LEVEL_TO_ZONE(level) ((level) >> 1)
#define ZONE_4 3
#define ZONE_6 5
#define ACT_CHAO_HUNT_D 17
// each zone's spring, and the tiles it takes
#define ANIM_SPRING_PLATFORM_4 526
#define ANIM_SPRING_PLATFORM_5 540
#define ANIM_SPRING_PLATFORM_6 582
#define TILES_SPRING_PLATFORM 28
// the spring at rest and sprung: the fourth and sixth zones' sprites have them the other way round from the other
#define VARIANT_REST 1
#define VARIANT_SPRUNG 0
#define VARIANT_REST_OTHER 0
#define VARIANT_SPRUNG_OTHER 1
// how fast it swings along its line, half a swing, where one that starts the other way starts, and a whole turn of
// the sine table
#define SWING_SPEED 4
#define HALF_SWING 0x80
#define SIN_PERIOD 0x400
// the frames it shows itself sprung
#define SPRUNG_FRAMES 12
// a hitbox that isn't there
#define HITBOX_INACTIVE -1
// a character's state: in the air, curled up, standing on an object, pushing, and dead
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_20 0x20
#define MOVESTATE_DEAD 0x80
// the poses: walking, curled up, and sent up by a spring
#define CHARSTATE_WALK_A 4
#define CHARSTATE_SPINATTACK 5
#define CHARSTATE_SPRING 17
// how fast the spring sends a character up, in 256ths of a pixel a frame: 7.5 pixels
#define SPRING_SPEED (-0x780)
// the sound of a spring
#define SE_SPRING 170
// what the solid check says of a character: pushing it, and under it, at its left, at its right or caught in it
#define SOLID_PUSHED 0x20
#define SOLID_SIDES 0x170000
// how near one of its sides a character is put beside it, how far below their middle the ground is looked for, and
// how far the ground and the ceiling are looked for
#define BESIDE_REACH 8
#define FEET_BELOW 9
#define GROUND_STEP 8

/** A box around a place, by how far each side is from it, as the solid checks take a character's body. */
struct Box {
  s8 left, top, right, bottom;
};

/** The body of a character, a little narrower than its box at the top and the bottom, and 5 pixels wider each side. */
#define BODY_BOX(p) { -((p).unkE + 5), (1 - (p).unkF), +((p).unkE + 5), ((p).unkF - 1) }

/** The spring's task: its entity, its sprite, where in its swing it starts, how far it has swung each way, in 256ths
 *  of a pixel, how fast it swings across and up and down, and the frames since it was sprung. */
struct MovingSpring {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u16 phase;
  /* 0x40 */ s32 qOffsetX;
  /* 0x44 */ s32 qOffsetY;
  /* 0x48 */ s16 speedX;
  /* 0x4A */ s16 speedY;
  /* 0x4C */ u16 sprungFrames;
};

/** CreateEntity_MovingSpring, 0x0808AF78: the task of a moving spring, for its entity. Its entity's third and fourth
 *  numbers are how far it swings across and up and down: it swings the longer way, starting the other way when that
 *  way's own number, the first or the second, is below zero. Its sprite is its zone's, at rest. */
void CreateEntity_MovingSpring(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  // the original keeps the zone in this register, which the console's compiler doesn't choose by itself
#ifdef MATCHING
  register u32 zone asm("r9") = (u8)LEVEL_TO_ZONE(gCurrentLevel);
#else
  u8 zone = LEVEL_TO_ZONE(gCurrentLevel);
#endif
  struct Task *t = TaskCreate(CODE(Task_MovingSpringMain), sizeof(struct MovingSpring), 0x2000, 0,
                              CODE(TaskDestructor_MovingSpring));
  struct MovingSpring *spring = TASK_DATA(t);
  struct Sprite *s = &spring->s;

  spring->base.regionX = regionX;
  spring->base.regionY = regionY;
  spring->base.me = me;
  spring->base.meX = me->x;
  spring->base.id = id;

  spring->qOffsetX = 0;
  spring->qOffsetY = 0;
  spring->sprungFrames = 0;

  if (me->d[2] > me->d[3]) {
    // across
    if ((s8)me->d[0] >= 0) {
      spring->speedX = SWING_SPEED;
      spring->phase = 0;
      spring->speedY = 0;
    } else {
      spring->speedX = SWING_SPEED;
      spring->phase = HALF_SWING;
      spring->speedY = 0;
    }
  } else {
    // up and down
    if ((s8)me->d[1] >= 0) {
      spring->speedX = 0;
      spring->speedY = SWING_SPEED;
      spring->phase = 0;
    } else {
      spring->speedX = 0;
      spring->speedY = SWING_SPEED;
      spring->phase = HALF_SWING;
    }
  }

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  if (zone == ZONE_4) {
    s->graphics.dest = VramMalloc(TILES_SPRING_PLATFORM);
    s->graphics.anim = ANIM_SPRING_PLATFORM_4;
    s->variant = VARIANT_REST;
  } else if ((zone == ZONE_6) || (gCurrentLevel == ACT_CHAO_HUNT_D)) {
    s->graphics.dest = VramMalloc(TILES_SPRING_PLATFORM);
    s->graphics.anim = ANIM_SPRING_PLATFORM_6;
    s->variant = VARIANT_REST;
  } else {
    s->graphics.dest = VramMalloc(TILES_SPRING_PLATFORM);
    s->graphics.anim = ANIM_SPRING_PLATFORM_5;
    s->variant = VARIANT_REST_OTHER;
  }

  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** How far the spring has swung each way, along its sine as the stage's time goes on. */
#define SPRING_SWUNG()                                                                                             \
  if (spring->speedX != 0) {                                                                                       \
    spring->qOffsetX                                                                                               \
        = ((me->d[2] << 11) * SIN((spring->speedX * ((gStageTime + spring->phase) & 0xFF)) & (SIN_PERIOD - 1)))    \
          >> 14;                                                                                                   \
  }                                                                                                                \
                                                                                                                   \
  if (spring->speedY != 0) {                                                                                       \
    spring->qOffsetY                                                                                               \
        = ((me->d[3] << 11) * SIN((spring->speedY * ((gStageTime + spring->phase) & 0xFF)) & (SIN_PERIOD - 1)))    \
          >> 14;                                                                                                   \
  }

/** Task_MovingSpringMain, 0x0808B130: a frame of the spring at rest. It moves along its swing, meets the characters,
 *  and once one is sent off it, shows itself sprung from the next frame. It goes when far off, and otherwise is
 *  drawn. */
void Task_MovingSpringMain(void) {
  s16 worldX, worldY;
  struct MovingSpring *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;

  SPRING_SWUNG()

  worldX = TO_WORLD_POS(spring->base.meX, spring->base.regionX);
  worldY = TO_WORLD_POS(me->y, spring->base.regionY);

  s->x = worldX - gStageCamera.x + (spring->qOffsetX >> 8);
  s->y = worldY - gStageCamera.y + (spring->qOffsetY >> 8);

#ifndef MATCHING
  TIME(0x0808B130, 0x0808B15A, spring->speedX != 0 ? 0x0808B15Du : 0x0808B189u, IW, IW, IW, IW);
  if (spring->speedX != 0) {
    TIME(0x0808B15C, 0x0808B186, 0x0808B189u, EW, IW, IW, IW, (gStageTime + spring->phase) & 0xFF, ROM,
         SIN((spring->speedX * ((gStageTime + spring->phase) & 0xFF)) & (SIN_PERIOD - 1)), IW);
  }
  TIME(0x0808B188, 0x0808B192, spring->speedY != 0 ? 0x0808B195u : 0x0808B1C1u, IW);
  if (spring->speedY != 0) {
    TIME(0x0808B194, 0x0808B1BE, 0x0808B1C1u, EW, IW, IW, IW, (gStageTime + spring->phase) & 0xFF, ROM,
         SIN((spring->speedY * ((gStageTime + spring->phase) & 0xFF)) & (SIN_PERIOD - 1)), IW);
  }
  TIME(0x0808B1C0, 0x0808B206, 0x0808B4A9u, IW, IW, EW, IW, IW, IW, IW, IW, IW, IW);
#endif
  if (MovingSpringMeetPlayers(spring, s, worldX, worldY)) {
    gCurTask->main = CODE(Task_MovingSpringSprung);
    TIME(0x0808B208, 0x0808B212, 0x0808B215u, IW, IW);
  }
#ifndef MATCHING
  else {
    TIME(0x0808B208, 0x0808B20A, 0x0808B215u);
  }

  {
    s32 far = 1;
    TIME(0x0808B214, 0x0808B222, worldX > gStageCamera.x + 368 ? 0x0808B245u : 0x0808B225u, IW);
    if (worldX <= gStageCamera.x + 368) {
      TIME(0x0808B224, 0x0808B22A, worldX < gStageCamera.x - 128 ? 0x0808B245u : 0x0808B22Du);
      if (worldX >= gStageCamera.x - 128) {
        TIME(0x0808B22C, 0x0808B23A, worldY > gStageCamera.y + 288 ? 0x0808B245u : 0x0808B23Du, IW);
        if (worldY <= gStageCamera.y + 288) {
          far = worldY < gStageCamera.y - 128;
          TIME(0x0808B23C, 0x0808B242, far ? 0x0808B245u : 0x0808B299u);
        }
      }
    }
    if (far) {
      TIME(0x0808B244, 0x0808B250, (u16)(s->x + 128) > 496 ? 0x0808B269u : 0x0808B253u, IW);
      if ((u16)(s->x + 128) <= 496) {
        TIME(0x0808B252, 0x0808B25A, s->y + 128 < 0 ? 0x0808B269u : 0x0808B25Du, IW);
        if (s->y + 128 >= 0) TIME(0x0808B25C, 0x0808B266, s->y <= 288 ? 0x0808B299u : 0x0808B269u, IW);
      }
    }
  }
#endif

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TIME(0x0808B268, 0x0808B274, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0808B276, 0x0808B276, 0x0808B2A5u);
    TIME(0x0808B2A4, 0x0808B2B0, BACK);
    return;
  }

  TIME(0x0808B298, 0x0808B29C, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x0808B29E, 0x0808B2A2, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0808B2A4, 0x0808B2B0, BACK);
}

/** Task_MovingSpringSprung, 0x0808B2B4, Task_808B5AC in the decompilation: a frame of the spring just sprung. It
 *  moves and meets the characters the same, and after 12 frames is at rest again. It goes when far off, and otherwise
 *  is drawn. */
void Task_MovingSpringSprung(void) {
  s16 worldX, worldY;
  struct MovingSpring *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;

  SPRING_SWUNG()

  worldX = TO_WORLD_POS(spring->base.meX, spring->base.regionX);
  worldY = TO_WORLD_POS(me->y, spring->base.regionY);

  MovingSpringMeetPlayers(spring, s, worldX, worldY);

  s->x = worldX - gStageCamera.x + (spring->qOffsetX >> 8);
  s->y = worldY - gStageCamera.y + (spring->qOffsetY >> 8);

  if (++spring->sprungFrames > SPRUNG_FRAMES) {
    u8 zone = LEVEL_TO_ZONE(gCurrentLevel);
    if (zone == ZONE_4) {
      s->variant = VARIANT_REST;
    } else if ((zone == ZONE_6) || (gCurrentLevel == ACT_CHAO_HUNT_D)) {
      s->variant = VARIANT_REST;
    } else {
      s->variant = VARIANT_REST_OTHER;
    }

    gCurTask->main = CODE(Task_MovingSpringMain);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** MovingSpringMeetPlayers, 0x0808B4A8, sub_808B7A0 in the decompilation: the spring against each character that
 *  isn't dead. One standing on it, or Amy's hammer on it, is sent up in the spring's pose, half as fast again off
 *  the hammer from the air, and the spring shows itself sprung with its sound. Then a character is put beside it when
 *  their body is in it, and is solid against it, kept where they were across once sent up: one under or beside it
 *  where the stage says so is curled up into the air, and one no longer pushing it walks. It answers whether it sent
 *  anyone up. */
bool32 MovingSpringMeetPlayers(struct MovingSpring *spring, struct Sprite *s, s32 worldX, s32 worldY) {
  bool32 result = FALSE;
  s32 i = 0;
#ifndef MATCHING
  // (for the console's time, which is said for one character)
  s32 one = gNumSingleplayerCharacters == 1;
  if (one) {
    TIME(0x0808B4A8, 0x0808B4CA, 0x0808B4DDu);
    TIME(0x0808B4DC, 0x0808B4E4, (gStagePlayer.moveState & MOVESTATE_DEAD) ? 0x0808B4E7u : 0x0808B4E9u, IW);
    if (gStagePlayer.moveState & MOVESTATE_DEAD) {
      TIME(0x0808B4E6, 0x0808B4E6, 0x0808B823u);
    } else {
      TIME(0x0808B4E8, 0x0808B4EC, 0x0808B4F5u);
      TIME(0x0808B4F4, 0x0808B502, 0x0808B50Bu, IW, IW);
      TIME(0x0808B50A, 0x0808B518, 0x0808B521u, IW, IW);
      TIME(0x0808B520, 0x0808B52C, 0x0808B535u, IW, IW);
      TIME(0x0808B534, 0x0808B546, 0x0809B2C5u, IW, IW);
      TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305u);
      TIME(0x0809B304, 0x0809B31C, 0x0809B311u, IW, IW);
      TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
      TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
      TIME(0x0809B310, 0x0809B31C, 0x0809B31Fu, IW, IW);
      TIME(0x0809B31E, 0x0809B320, BACK);
      TIME(0x0808B548, 0x0808B566, 0x0808B56Bu, IW, IW);
      TIME(0x0808B56A, 0x0808B56E, 0x0800A769u);
    }
  }
#endif

  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      s8 body[4] = BODY_BOX(PLAYER_AT(i));
      s32 hammer = Coll_AmyHammer_Spring(s, worldX + (spring->qOffsetX >> 8), worldY + (spring->qOffsetY >> 8),
                                         &PLAYER_AT(i));
      s32 prevX;

#ifndef MATCHING
      if (one) {
        s32 stood = gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ;
        TIME(0x0808B570, 0x0808B574, 0x0808B58Du);
        TIME(0x0808B58C, 0x0808B594, stood ? 0x0808B597u : 0x0808B5A7u, IW);
        if (stood) {
          TIME(0x0808B596, 0x0808B598, 0x0808B5A1u);
          TIME(0x0808B5A0, 0x0808B5A4, gStagePlayer.unk28 == (u32)s ? 0x0808B5ADu : 0x0808B5A7u, IW);
        }
        if (!stood || gStagePlayer.unk28 != (u32)s) {
          TIME(0x0808B5A6, 0x0808B5A8, hammer ? 0x0808B5ADu : 0x0808B5ABu);
          if (!hammer) TIME(0x0808B5AA, 0x0808B5AA, 0x0808B6B3u);
        }
      }
#endif

      if (((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && (PLAYER_AT(i).unk28 == (u32)s)) || hammer) {
        u8 zone = LEVEL_TO_ZONE(gCurrentLevel);

        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        PLAYER_AT(i).unk40 = CHARSTATE_SPRING;
        BODY_SPRITE_AT(i).s.prevVariant = 0xFF;
        PLAYER_AT(i).speedAirY = SPRING_SPEED;

        if (hammer) {
          if (!(PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ)) {
            PLAYER_AT(i).speedAirY += PLAYER_AT(i).speedAirY >> 1;
          }
        }

        spring->sprungFrames = 0;

        if (zone == ZONE_4) {
          s->variant = VARIANT_SPRUNG;
        } else if ((zone == ZONE_6) || (gCurrentLevel == ACT_CHAO_HUNT_D)) {
          s->variant = VARIANT_SPRUNG;
        } else {
          s->variant = VARIANT_SPRUNG_OTHER;
        }

        m4aSongNumStart(SE_SPRING);
        result = TRUE;
      }

      prevX = PLAYER_AT(i).x;

#ifndef MATCHING
      if (one) {
        TIME(0x0808B6B2, 0x0808B6B4, 0x0808B6BDu);
        TIME(0x0808B6BC, 0x0808B6D6, 0x0808B6DFu, IW, IW, IW);
        TIME(0x0808B6DE, 0x0808B6E4, 0x0808B84Du);
      }
#endif
      MovingSpringPushBeside(s, worldX + (spring->qOffsetX >> 8), worldY + (spring->qOffsetY >> 8),
                             (struct Box *)body, &PLAYER_AT(i));

#ifndef MATCHING
      if (one) {
        TIME(0x0808B6E6, 0x0808B706, 0x0808B70Bu, IW, IW);
        TIME(0x0808B70A, 0x0808B70E, 0x080096B1u);
      }
#endif
      {
        s32 coll = sub_80096B0(s, worldX + (spring->qOffsetX >> 8), worldY + (spring->qOffsetY >> 8), &PLAYER_AT(i));

#ifndef MATCHING
        if (one) {
          s32 sprung = (s8)gStagePlayer.unk40 == CHARSTATE_SPRING;
          TIME(0x0808B710, 0x0808B714, 0x0808B731u);
          TIME(0x0808B730, 0x0808B738, sprung ? 0x0808B73Bu : 0x0808B74Bu, IW);
          if (sprung) {
            TIME(0x0808B73A, 0x0808B73C, 0x0808B749u);
            TIME(0x0808B748, 0x0808B748, 0x0808B74Bu, IW);
          }
          TIME(0x0808B74A, 0x0808B752, (coll & SOLID_SIDES) ? 0x0808B755u : 0x0808B7BDu);
        }
#endif
        if ((s8)PLAYER_AT(i).unk40 == CHARSTATE_SPRING) {
          PLAYER_AT(i).x = prevX;
        }

        if ((coll & SOLID_SIDES) && sub_80549FC()) {
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
          PLAYER_AT(i).moveState |= MOVESTATE_4;
          PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        }

#ifndef MATCHING
        if (one) {
          TIME(0x0808B7BC, 0x0808B7C2, (coll & SOLID_PUSHED) ? 0x0808B823u : 0x0808B7C5u);
          if (!(coll & SOLID_PUSHED)) {
            TIME(0x0808B7C4, 0x0808B7C6, 0x0808B7D5u);
            TIME(0x0808B7D4, 0x0808B7DA, (gStagePlayer.moveState & MOVESTATE_20) ? 0x0808B7DDu : 0x0808B823u, IW);
          }
        }
#endif
        if (!(coll & SOLID_PUSHED)) {
          if (PLAYER_AT(i).moveState & MOVESTATE_20) {
            PLAYER_AT(i).moveState &= ~MOVESTATE_20;
            Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
            PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
          }
        }
      }
    }
  } while (++i < gNumSingleplayerCharacters);

#ifndef MATCHING
  if (one) {
    TIME(0x0808B822, 0x0808B82E, 0x0808B833u, IW);
    TIME(0x0808B832, 0x0808B842, BACK);
  }
#endif
  return result;
}

/** MovingSpringPushBeside, 0x0808B84C, sub_808BB44 in the decompilation: a character whose body, a box around them,
 *  meets the spring's sprite at a place, put beside its left side when they're near it, or its right, and taken out
 *  of the ground and the ceiling there, no longer pushing or standing on anything. It answers whether they were. */
bool32 MovingSpringPushBeside(struct Sprite *s, s32 worldX, s32 worldY, struct Box *box, struct StagePlayer *p) {
  s32 res;
  s32 qPlayerX;
#ifdef MATCHING
  register s32 qBeside asm("r1");
  register s32 near asm("r2");
#else
  s32 qBeside;
  s32 near;
#endif

#ifndef MATCHING
  // (for the console's time: the original's tests of the two boxes, in its order)
  {
    s32 l = worldX + s->hitboxes[0].left, t = worldY + s->hitboxes[0].top;
    s32 r = worldX + s->hitboxes[0].right, b = worldY + s->hitboxes[0].bottom;
    s32 pl = (p->x >> 8) + box->left, pt = (p->y >> 8) + box->top;
    s32 pr = (p->x >> 8) + box->right, pb = (p->y >> 8) + box->bottom;
    int across, meet = 0;
    TIME(0x0808B84C, 0x0808B872, l > pl ? 0x0808B88Bu : 0x0808B875u, IW, IW, IW);
    if (l <= pl) TIME(0x0808B874, 0x0808B884, r >= pl ? 0x0808B897u : 0x0808B887u, IW);
    across = l <= pl && r >= pl;
    if (!across) {
      if (l <= pl) TIME(0x0808B886, 0x0808B888, l < pl ? 0x0808B975u : 0x0808B88Bu);
      if (l >= pl) {
        across = pr >= l;
        TIME(0x0808B88A, 0x0808B894, across ? 0x0808B897u : 0x0808B975u, IW);
      }
    }
    if (across) {
      TIME(0x0808B896, 0x0808B8AE, t > pt ? 0x0808B8C7u : 0x0808B8B1u, IW, IW, IW);
      if (t <= pt) TIME(0x0808B8B0, 0x0808B8C0, b >= pt ? 0x0808B8D3u : 0x0808B8C3u, IW);
      meet = t <= pt && b >= pt;
      if (!meet) {
        if (t <= pt) TIME(0x0808B8C2, 0x0808B8C4, t < pt ? 0x0808B975u : 0x0808B8C7u);
        if (t >= pt) {
          meet = pb >= t;
          TIME(0x0808B8C6, 0x0808B8D0, meet ? 0x0808B8D3u : 0x0808B975u, IW);
        }
      }
    }
    if (!meet) TIME(0x0808B974, 0x0808B980, BACK);
  }
#endif

  if (((worldX + s->hitboxes[0].left <= (p->x >> 8) + box->left
        && worldX + s->hitboxes[0].left + (s->hitboxes[0].right - s->hitboxes[0].left) >= (p->x >> 8) + box->left)
       || (worldX + s->hitboxes[0].left >= (p->x >> 8) + box->left
           && (p->x >> 8) + box->left + (box->right - box->left) >= worldX + s->hitboxes[0].left))
      && ((worldY + s->hitboxes[0].top <= (p->y >> 8) + box->top
           && worldY + s->hitboxes[0].top + (s->hitboxes[0].bottom - s->hitboxes[0].top) >= (p->y >> 8) + box->top)
          || (worldY + s->hitboxes[0].top >= (p->y >> 8) + box->top
              && (p->y >> 8) + box->top + (box->bottom - box->top) >= worldY + s->hitboxes[0].top))) {
    // beside its left side
    s32 beside = worldX + s->hitboxes[0].left - box->right;
    near = beside + BESIDE_REACH;
    qPlayerX = p->x;
    if ((qPlayerX >> 8) <= near) {
      qBeside = beside << 8;
      p->x = qBeside;
    } else {
      // beside its right side
#ifdef MATCHING
      register s32 beside asm("r0") = worldX + s->hitboxes[0].right - box->left;
#else
      s32 beside = worldX + s->hitboxes[0].right - box->left;
#endif
      near = beside - BESIDE_REACH;
      if ((qPlayerX >> 8) >= near) {
        qBeside = beside << 8;
        p->x = qBeside;
      } else {
        return FALSE;
      }
    }

    res = PlayerSensorCast((p->y >> 8) + FEET_BELOW, qBeside >> 8, p->unk27, +GROUND_STEP, NULL,
                           CODE(GetTileHeightAndRotation));

    if (res < 0) {
      p->y += res << 8;
    }

    res = PlayerSensorCast(p->y >> 8, p->x >> 8, p->unk27, -GROUND_STEP, NULL, CODE(GetTileHeightAndRotation));

    if (res < 0) {
      p->y += res << 8;
    }

    p->moveState &= ~MOVESTATE_20;
    p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    return TRUE;
  }

  return FALSE;
}

/** TaskDestructor_MovingSpring, 0x0808B984: the spring's tiles given back. */
void TaskDestructor_MovingSpring(struct Task *t) {
  struct MovingSpring *spring = TASK_DATA(t);
  TIME(0x0808B984, 0x0808B992, 0x08006C35u, IW, IW);
  VramFree(spring->s.graphics.dest);
  TIME(0x0808B994, 0x0808B996, BACK);
}
