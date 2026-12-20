// The ferris wheel's platforms: a platform that goes round and round a hook, at the end of an arm drawn as two
// segments, carrying whoever stands on it, and dipping a little under their weight.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "ferris_wheel.h"
#include "time.h"

// the platform's tiles, and where the hook's and the arm segment's are kept in the stage's sprite tiles
#define TILES_PLATFORM 18
#define VRAM_FERRIS_WHEEL_HOOK ((void *)0x06013020)
#define VRAM_FERRIS_WHEEL_SEGMENT ((void *)0x060130A0)
#define ANIM_FERRIS_WHEEL_HOOK 530
#define ANIM_FERRIS_WHEEL_SEGMENT 531
// the zone and the act that draw neither the hook nor the arm: the third zone, and the Chao hunt's third stage
#define LEVEL_TO_ZONE(level) ((level) >> 1)
#define ZONE_3 2
#define ACT_CHAO_HUNT_C 16
// a player's state: curled up, standing on an object, dead, and spinning up a dash
#define MOVESTATE_4 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_SPINDASH 0x400
// a hitbox that isn't there
#define HITBOX_INACTIVE -1
// how far the platform dips under a character, a turn of 1024 that goes up to a quarter, 16 a frame, and how much
// smaller than the sine its dip is
#define DIP_STEP 16
#define DIP_MOST 256
#define DIP_SLOWNESS 2500
// the arm's parts: the platform is at the third, and a segment is drawn at each of the two before it
#define ARM_PARTS 3
#define ARM_SEGMENTS 2

extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])

/** The platform's task: its entity, the platform's sprite, the arm segment's and the hook's, where on its round it
 *  starts, how far across it was last frame, how far across and down it is, in 2048ths of a pixel, how far it dips,
 *  whether it goes round the other way, how long its arm is, its entity's second number, and which characters stand
 *  on it, each a bit. */
struct FerrisWheel {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Sprite s2;
  /* 0x6C */ struct Sprite s3;
  /* 0x9C */ u16 start;
  /* 0xA0 */ s32 lastX;
  /* 0xA4 */ s32 offsetX;
  /* 0xA8 */ s32 offsetY;
  /* 0xAC */ s16 unkAC;
  /* 0xAE */ s16 unkAE;
  /* 0xB0 */ u16 dip;
  /* 0xB2 */ u8 forward;
  /* 0xB3 */ u8 arm;
  /* 0xB4 */ u8 unkB4;
  /* 0xB5 */ u8 unkB5;
  /* 0xB6 */ u8 riders;
}; /* 0xB8 */

// The processor shifts by a register's lowest byte, and a shift of 32 or more leaves nothing, where C's is undefined:
// the loop goes on for as many characters as the act says
#ifdef MATCHING
#define SHIFT_RIGHT(value, n) ((value) >> (n))
#define RIDER_BIT(n) (1 << (n))
#else
#define SHIFT_RIGHT(value, n) (((n) & 0xFF) < 32 ? (value) >> ((n) & 0xFF) : 0)
#define RIDER_BIT(n) (((n) & 0xFF) < 32 ? 1 << ((n) & 0xFF) : 0)
#endif
// whether a character stands on the platform, each a bit of its number
#define GET_BIT(x, n) (SHIFT_RIGHT((x), (n)) & 1)
#define SET_BIT(x, n) ((x) |= RIDER_BIT(n))
#define CLEAR_BIT(x, n) ((x) &= ~RIDER_BIT(n))

// each stage's platform, by its animation
extern const u16 gFerrisWheelPlatformAnims[];

s32 Div(s32 num, s32 denom);
void VramFree(void *addr);
u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);

/** CreateEntity_FerrisWheel, 0x0808F4AC: the platform's task for its entity on the map, with nobody on it and no dip.
 *  Its entity's first number says where on its round it starts, in sixteenths, and the bigger of its third and
 *  fourth is its arm's length, the third for one way round and the fourth for the other. Its three sprites are the
 *  stage's platform, the hook and the arm's segment. */
void CreateEntity_FerrisWheel(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_FerrisWheel), sizeof(struct FerrisWheel), 0x2000, 0,
                              CODE(TaskDestructor_FerrisWheel));
  struct FerrisWheel *wheel = TASK_DATA(t);
  struct Sprite *s, *s2, *s3;

  wheel->base.regionX = regionX;
  wheel->base.regionY = regionY;
  wheel->base.me = me;
  wheel->base.meX = me->x;
  wheel->base.id = id;

  wheel->offsetX = 0;
  wheel->offsetY = 0;
  wheel->unkAC = 0;
  wheel->unkAE = 0;

  wheel->start = (me->d[0] & 0xF) << 7;
  wheel->unkB4 = me->d[1];
  wheel->unkB5 = 0;
  wheel->dip = 0;
  wheel->lastX = 0;
  wheel->riders = 0;

  if (me->d[2] > me->d[3]) {
    wheel->arm = me->d[2];
    wheel->forward = 1;
  } else {
    wheel->arm = me->d[3];
    wheel->forward = 0;
  }

  s = &wheel->s;

  // the sprite's place is where it is in the stage, until its task puts it on the screen
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_PLATFORM);
  s->graphics.anim = gFerrisWheelPlatformAnims[gCurrentLevel];
  s->variant = 0;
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

  s3 = &wheel->s3;
  s3->graphics.dest = VRAM_FERRIS_WHEEL_HOOK;
  s3->oamFlags = SPRITE_OAM_ORDER(18);
  s3->graphics.size = 0;
  s3->graphics.anim = ANIM_FERRIS_WHEEL_HOOK;
  s3->variant = 0;
  s3->animCursor = 0;
  s3->qAnimDelay = 0;
  s3->prevVariant = 0xFF;
  s3->animSpeed = SPRITE_ANIM_SPEED_1;
  s3->palId = 0;
  s3->hitboxes[0].index = HITBOX_INACTIVE;
  s3->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s3);

  s2 = &wheel->s2;
  s2->graphics.dest = VRAM_FERRIS_WHEEL_SEGMENT;
  s2->oamFlags = SPRITE_OAM_ORDER(18);
  s2->graphics.size = 0;
  s2->graphics.anim = ANIM_FERRIS_WHEEL_SEGMENT;
  s2->variant = 0;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant = 0xFF;
  s2->animSpeed = SPRITE_ANIM_SPEED_1;
  s2->palId = 0;
  s2->hitboxes[0].index = HITBOX_INACTIVE;
  s2->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s2);
}

/** Task_FerrisWheel, 0x0808F6B4: the platform going round its hook as the stage's time goes on, as fast as its
 *  entity's second number says, at the end of its arm. Whoever stood on it last frame goes across with it. Each
 *  character alive can stand on it, and is kept 20 pixels above it, or 15 curled up or spinning up a dash; it dips
 *  further while someone stands on it and comes back up after. It goes once far off. The hook and the two segments
 *  of its arm are drawn too, but in the third zone and the Chao hunt's third stage. */
void Task_FerrisWheel(void) {
  struct Sprite *s;
  struct Sprite *s3;
  struct Sprite *s2;
  struct FerrisWheel *wheel;
  s16 worldX;
  s16 worldY;
  struct MapEntity *me;
  s32 armX;
  s32 armY;
  s32 i;
  u8 j;

  wheel = TASK_DATA(gCurTask);
  s = &wheel->s;
  s3 = &wheel->s3;
  s2 = &wheel->s2;
  me = wheel->base.me;

  TIME(0x0808F6B4, 0x0808F6EE, wheel->forward ? 0x0808F6F1u : 0x0808F761u, IW, IW, IW, IW);
  if (wheel->forward) {
    wheel->offsetX = SIN((((s8)me->d[1] * gUnknown_03005120 + wheel->start) & 0x7FF) >> 1) * wheel->arm;
    wheel->offsetY = COS((((s8)me->d[1] * gUnknown_03005120 + wheel->start) & 0x7FF) >> 1) * wheel->arm;
  } else {
    wheel->offsetX = SIN(((-(s8)me->d[1] * gUnknown_03005120 + wheel->start) & 0x7FF) >> 1) * wheel->arm;
    wheel->offsetY = COS(((-(s8)me->d[1] * gUnknown_03005120 + wheel->start) & 0x7FF) >> 1) * wheel->arm;
  }

  worldX = TO_WORLD_POS(wheel->base.meX, wheel->base.regionX);
  worldY = TO_WORLD_POS(me->y, wheel->base.regionY);

  armX = wheel->offsetX >> 11;
  armY = wheel->offsetY >> 11;

  s->x = worldX - gStageCamera.x + armX;
  s->y = worldY - gStageCamera.y + armY;

#ifndef MATCHING
  if (!wheel->forward) {
    TIME(0x0808F760, 0x0808F826, LEVEL_TO_ZONE(gCurrentLevel) == ZONE_3 ? 0x0808F83Bu : 0x0808F829u,
         EW, IW, IW, ROM, IW, IW, EW, IW, ROM, IW, IW, IW, IW, EW, IW, IW, IW, IW, IW, IW, IW, IW);
    if (LEVEL_TO_ZONE(gCurrentLevel) != ZONE_3) {
      TIME(0x0808F828, 0x0808F82A, gCurrentLevel == ACT_CHAO_HUNT_C ? 0x0808F83Bu : 0x0808F82Du);
    }
  }
#endif
  if ((LEVEL_TO_ZONE(gCurrentLevel) != ZONE_3) && (gCurrentLevel != ACT_CHAO_HUNT_C)) {
    s3->x = worldX - gStageCamera.x;
    s3->y = worldY - gStageCamera.y;
#ifndef MATCHING
    if (!wheel->forward) {
      TIME(0x0808F82C, 0x0808F838, 0x0808F83Bu, IW, IW, IW, IW);
    }
#endif
  }

#ifndef MATCHING
  if (!wheel->forward) {
    TIME(0x0808F83A, 0x0808F85A, 0x0808F8D3u, IW);
  }
#endif
  i = 0;
  do {
#ifndef MATCHING
    if (!wheel->forward && i == 0 && !GET_BIT(wheel->riders, 0) && !(PLAYER_AT(0).moveState & MOVESTATE_DEAD)) {
      TIME(0x0808F8D2, 0x0808F8D4, 0x0808F8EDu);
      TIME(0x0808F8EC, 0x0808F8F6, 0x0808F8FBu, IW);
      TIME(0x0808F8FA, 0x0808F918, 0x0808F91Du);
      TIME(0x0808F91C, 0x0808F920, 0x0800B2BDu);
    }
#endif
    if (GET_BIT(wheel->riders, i)) {
      // an eighth of how far it went, in 2048ths, is that in 256ths; every other frame takes one more
      if (gUnknown_03005120 & 0x1) {
        PLAYER_AT(i).x += ((wheel->offsetX - wheel->lastX) >> 3) + 1;
      } else {
        PLAYER_AT(i).x += ((wheel->offsetX - wheel->lastX) >> 3) + 0;
      }
    }

    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      Coll_Player_PlatformCrumbling(s, worldX + armX, worldY + armY, &PLAYER_AT(i));
#ifndef MATCHING
      if (!wheel->forward && i == 0 && !((PLAYER_AT(0).moveState & MOVESTATE_STOOD_ON_OBJ) && PLAYER_AT(0).unk28 == (u32)s)) {
        TIME(0x0808F924, 0x0808F926, 0x0808F941u);
        TIME(0x0808F940, 0x0808F948, 0x0808F9D9u, IW);
      }
#endif

      if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && PLAYER_AT(i).unk28 == (u32)s) {
        SET_BIT(wheel->riders, i);

        wheel->dip += DIP_STEP;

        if (wheel->dip > DIP_MOST) {
          wheel->dip = DIP_MOST;
        }

        if (PLAYER_AT(i).moveState & (MOVESTATE_SPINDASH | MOVESTATE_4)) {
          PLAYER_AT(i).y = ((worldY + armY) - 15) << 8;
        } else {
          PLAYER_AT(i).y = ((worldY + armY) - 20) << 8;
        }
      } else {
        CLEAR_BIT(wheel->riders, i);
#ifndef MATCHING
        if (!wheel->forward && i == 0 && wheel->dip <= DIP_STEP) {
          TIME(0x0808F9D8, 0x0808F9F0, 0x0808F9F9u, IW, IW, IW);
          TIME(0x0808F9F8, 0x0808F9FA, 0x0808FA15u, IW);
        }
#endif

        if (wheel->dip > DIP_STEP) {
          wheel->dip -= DIP_STEP;
        } else {
          wheel->dip = 0;
        }
      }
    } else {
      if (GET_BIT(wheel->riders, i)) {
        CLEAR_BIT(wheel->riders, i);
      }
    }
  } while (++i < (s8)gUnknown_03005088);
  TIME(0x0808FA14, 0x0808FA20, 0x0808FA25u, IW);

  TIME(0x0808FA24, 0x0808FA36, worldX > gStageCamera.x + 368 ? 0x0808FA5Bu : 0x0808FA39u, IW);
#ifndef MATCHING
  if (worldX <= gStageCamera.x + 368) {
    TIME(0x0808FA38, 0x0808FA3E, worldX < gStageCamera.x - 128 ? 0x0808FA5Bu : 0x0808FA41u);
    if (worldX >= gStageCamera.x - 128) {
      TIME(0x0808FA40, 0x0808FA50, worldY > gStageCamera.y + 288 ? 0x0808FA5Bu : 0x0808FA53u, IW);
      if (worldY <= gStageCamera.y + 288) {
        TIME(0x0808FA52, 0x0808FA58, worldY >= gStageCamera.y - 128 ? 0x0808FAA1u : 0x0808FA5Bu);
      }
    }
  }
#endif
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, wheel->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  {
    s32 alongX = 0;
    s32 alongY = 0;

    TIME(0x0808FAA0, 0x0808FAB8, 0x080997E5u, IW, ROM);
#ifndef MATCHING
    if (gba_clock_swi(0x080997E4, 6, (u32)SIN(wheel->dip), (u32)DIP_SLOWNESS, 0, NULL) == 0)
      TIME(0x080997E6, 0x080997E6, 0x0808FABDu);
#endif
    s->y += Div(SIN(wheel->dip), DIP_SLOWNESS);

    TIME(0x0808FABC, 0x0808FAC6, 0x08004159u, IW, IW);
    DisplaySprite(s);

    TIME(0x0808FACA, 0x0808FADA, LEVEL_TO_ZONE(gCurrentLevel) == ZONE_3 ? 0x0808FB3Du : 0x0808FADDu, IW);
#ifndef MATCHING
    if (LEVEL_TO_ZONE(gCurrentLevel) != ZONE_3) {
      TIME(0x0808FADC, 0x0808FADE, gCurrentLevel == ACT_CHAO_HUNT_C ? 0x0808FB3Du : 0x0808FAE1u);
    }
#endif
    if ((LEVEL_TO_ZONE(gCurrentLevel) != ZONE_3) && (gCurrentLevel != ACT_CHAO_HUNT_C)) {
      TIME(0x0808FAE0, 0x0808FAE2, 0x08004159u);
      DisplaySprite(s3);

      TIME(0x0808FAE6, 0x0808FAEC, 0x080997E5u, IW);
#ifndef MATCHING
      if (gba_clock_swi(0x080997E4, 6, (u32)wheel->offsetX, (u32)ARM_PARTS, 0, NULL) == 0)
        TIME(0x080997E6, 0x080997E6, 0x0808FAF1u);
#endif
      armX = Div(wheel->offsetX, ARM_PARTS);
      TIME(0x0808FAF0, 0x0808FAF8, 0x080997E5u, IW);
#ifndef MATCHING
      if (gba_clock_swi(0x080997E4, 6, (u32)wheel->offsetY, (u32)ARM_PARTS, 0, NULL) == 0)
        TIME(0x080997E6, 0x080997E6, 0x0808FAFDu);
#endif
      armY = Div(wheel->offsetY, ARM_PARTS);

      TIME(0x0808FAFC, 0x0808FB04, 0x0808FB07u);
      for (j = 0; j < ARM_SEGMENTS; j++) {
        alongX += armX;
        alongY += armY;

        s2->x = worldX - gStageCamera.x + (alongX >> 11);
        s2->y = worldY - gStageCamera.y + (alongY >> 11);

        TIME(0x0808FB06, 0x0808FB2E, 0x08004159u, IW, IW, IW, IW);
        DisplaySprite(s2);
        TIME(0x0808FB32, 0x0808FB3A, j == 0 ? 0x0808FB07u : 0x0808FB3Du);
      }
    }
  }

  wheel->lastX = wheel->offsetX;
  TIME(0x0808FB3C, 0x0808FB52, BACK, IW, IW);
}

/** TaskDestructor_FerrisWheel, 0x0808FB64: the platform gone, its tiles given back. */
void TaskDestructor_FerrisWheel(struct Task *t) {
  struct FerrisWheel *wheel = TASK_DATA(t);
  VramFree(wheel->s.graphics.dest);
}
