// Two slow platforms. One sinks slowly while a character stands on it, until it meets the ground, and climbs back
// to its place once left alone. The other rises slowly while a character stands on it and comes back down once left
// alone; a character it carries past the height its entity gives is lost.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/platforms_085_089.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "platforms_slow.h"

typedef s32 (*SensorFunc)(s32 pos, s32 other, u32 layerAndFlags, u8 *outRotation);

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation, SensorFunc func);
void VramFree(void *addr);

// the rising platform's sprite and the tiles it takes
#define ANIM_PLATFORM_RISING 523
#define TILES_PLATFORM_RISING 18
// where the sprite is among the others drawn
#define ORDER_PLATFORM 18
#define PRIORITY_PLATFORM 2
// a hitbox that isn't there
#define HITBOX_INACTIVE -1
// the sprite's last picture, not yet known
#define VARIANT_UNKNOWN 0xFF
// which way the platform would swing, and the phase it would start the other way from: kept, never used
#define RATE_SWING 4
#define PHASE_OTHER_WAY 0x80
// what the solid check says of a player standing on it
#define ON_TOP 0x8
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
// a character the solid check doesn't lift onto the platform
#define MOVESTATE_NO_LIFT 0x400
// how far the platform moves in a frame, in 256ths of a pixel: three quarters of a pixel
#define Q_STEP 0xC0
// how far a character is lifted when landing on the sinking platform
#define Q_LANDING_LIFT 0x200
// how far under its middle the sinking platform looks for the ground, and how far under theirs a character does
#define GROUND_UNDER_PLATFORM 22
#define GROUND_UNDER_PLAYER 16
// how far the ground check goes in a step
#define GROUND_STEP 8
// how far above its place the platform is checked against the character standing on it
#define STAND_CHECK_UP 4
// the height the rising platform's entity gives, in pixels for each of its units
#define RISE_UNIT 8

/** The platform's task: its entity and sprite, how far it has moved from its place, in 256ths of a pixel, and which
 *  characters stand on it, a bit for each. The phase and rates are set as a swinging platform's and never used. */
struct PlatformSlow {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u16 phase;
  /* 0x3E */ u16 unk3E;
  /* 0x40 */ s32 qOffsetX;
  /* 0x44 */ s32 qOffsetY;
  /* 0x48 */ u16 rateX;
  /* 0x4A */ u16 rateY;
  /* 0x4C */ s32 unk4C;
  /* 0x50 */ u8 stoodOn;
};

// each level's sinking platform: its sprite, its picture and its tiles
extern const u16 gUnknown_086C8CDC[][3];

/** CreateEntity_Platform_SlowDescent, 0x0808DB58: the task of a platform that sinks under a character, for its
 *  entity, and its sprite, the level's own. */
void CreateEntity_Platform_SlowDescent(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Platform_SlowDescent), sizeof(struct PlatformSlow), 0x2000, 0,
                              CODE(TaskDestructor_Platforms_085_089));
  struct PlatformSlow *platform = TASK_DATA(t);
  struct Sprite *s = &platform->s;

  platform->base.regionX = regionX;
  platform->base.regionY = regionY;
  platform->base.me = me;
  platform->base.meX = me->x;
  platform->base.id = id;

  platform->qOffsetX = 0;
  platform->qOffsetY = 0;
  platform->stoodOn = 0;
  platform->unk4C = 0;

  if (me->d[2] > me->d[3]) {
    if ((s8)me->d[0] >= 0) {
      platform->rateX = RATE_SWING;
      platform->phase = 0;
      platform->rateY = 0;
    } else {
      platform->rateX = RATE_SWING;
      platform->phase = PHASE_OTHER_WAY;
      platform->rateY = 0;
    }
  } else {
    if ((s8)me->d[1] >= 0) {
      platform->rateX = 0;
      platform->rateY = RATE_SWING;
      platform->phase = 0;
    } else {
      platform->rateX = 0;
      platform->rateY = RATE_SWING;
      platform->phase = PHASE_OTHER_WAY;
    }
  }

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(gUnknown_086C8CDC[gCurrentLevel][2]);
  s->graphics.anim = gUnknown_086C8CDC[gCurrentLevel][0];
  s->variant = gUnknown_086C8CDC[gCurrentLevel][1];

  s->oamFlags = SPRITE_OAM_ORDER(ORDER_PLATFORM);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = VARIANT_UNKNOWN;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(PRIORITY_PLATFORM);

  UpdateSpriteAnimation(s);
}

/** Task_Platform_SlowDescent, 0x0808DCE8: a frame of the sinking platform. A character standing on it goes down with
 *  it while there's no ground under the platform, is let go when no longer over it, and stops on the ground when
 *  their feet reach it; anyone else finds it solid and is noted when landing on it. It sinks while anyone stands on
 *  it and no ground is under it, and climbs back otherwise. It goes when far off, and otherwise is drawn. */
void Task_Platform_SlowDescent(void) {
  struct PlatformSlow *platform;
  struct Sprite *s;
  s16 worldX, worldY;
  struct MapEntity *me;
  s32 i;
  u32 layer = 0;
  platform = TASK_DATA(gCurTask);
  s = &platform->s;
  me = platform->base.me;

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  i = 0;
  do {
    if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && (PLAYER_AT(i).unk28 == (u32)s)) {
      s8 ground = EntitySensorCast(worldY + (platform->qOffsetY >> 8) + GROUND_UNDER_PLATFORM, worldX,
                                   PLAYER_AT(i).unk27, GROUND_STEP, NULL, CODE(GetTileHeightAndRotation));

      if (!Coll_Player_Entity_Intersection(s, worldX + (platform->qOffsetX >> 8),
                                           worldY + (platform->qOffsetY >> 8) - STAND_CHECK_UP, &PLAYER_AT(i))) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        PLAYER_AT(i).unk28 = 0;
        platform->stoodOn &= ~(1 << i);
      } else {
        s8 res;
        platform->stoodOn |= (1 << i);

        if (ground >= 0) {
          PLAYER_AT(i).y += Q_STEP;
        }

        res = EntitySensorCast((PLAYER_AT(i).y >> 8) + GROUND_UNDER_PLAYER, (PLAYER_AT(i).x >> 8) + 0,
                               PLAYER_AT(i).unk27, GROUND_STEP, NULL, CODE(GetTileHeightAndRotation));

        if (res < 0) {
          PLAYER_AT(i).y += res << 8;
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        }
      }
    } else {
      if (Coll_Player_PlatformCrumbling(s, worldX, worldY + (platform->qOffsetY >> 8), &PLAYER_AT(i)) & ON_TOP) {
        if (!(PLAYER_AT(i).moveState & MOVESTATE_NO_LIFT)) {
          PLAYER_AT(i).y -= Q_LANDING_LIFT;
        }
        platform->stoodOn |= (1 << i);
      } else {
        platform->stoodOn &= ~(1 << i);
      }
    }

    if (i == 0) {
      layer = gStagePlayer.unk27;
    }
  } while (++i < (s8)gUnknown_03005088);

  if (platform->stoodOn != 0) {
    s8 res = EntitySensorCast(worldY + (platform->qOffsetY >> 8) + GROUND_UNDER_PLATFORM, worldX, layer, GROUND_STEP,
                              NULL, CODE(GetTileHeightAndRotation));

    if (res >= 0) {
      platform->qOffsetY += Q_STEP;
    }
  } else {
    if (platform->qOffsetY != 0) {
      platform->qOffsetY -= Q_STEP;
    }
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + (platform->qOffsetY >> 8);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** CreateEntity_Platform089, 0x0808E0A0: the task of a platform that rises under a character, for its entity, and
 *  its sprite. */
void CreateEntity_Platform089(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Platform089), sizeof(struct PlatformSlow), 0x2000, 0,
                              CODE(TaskDestructor_Platforms_085_089));
  struct PlatformSlow *platform = TASK_DATA(t);
  struct Sprite *s = &platform->s;

  platform->base.regionX = regionX;
  platform->base.regionY = regionY;
  platform->base.me = me;
  platform->base.meX = me->x;
  platform->base.id = id;

  platform->qOffsetX = 0;
  platform->qOffsetY = 0;
  platform->unk4C = 0;

  if (me->d[2] > me->d[3]) {
    if ((s8)me->d[0] >= 0) {
      platform->rateX = RATE_SWING;
      platform->phase = 0;
      platform->rateY = 0;
    } else {
      platform->rateX = RATE_SWING;
      platform->phase = PHASE_OTHER_WAY;
      platform->rateY = 0;
    }
  } else {
    if ((s8)me->d[1] >= 0) {
      platform->rateX = 0;
      platform->rateY = RATE_SWING;
      platform->phase = 0;
    } else {
      platform->rateX = 0;
      platform->rateY = RATE_SWING;
      platform->phase = PHASE_OTHER_WAY;
    }
  }

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_PLATFORM_RISING);
  s->graphics.anim = ANIM_PLATFORM_RISING;
  s->variant = 0;

  s->oamFlags = SPRITE_OAM_ORDER(ORDER_PLATFORM);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = VARIANT_UNKNOWN;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(PRIORITY_PLATFORM);

  UpdateSpriteAnimation(s);
}

/** Task_Platform089, 0x0808E1FC: a frame of the rising platform. A character standing on it goes up with it, is let
 *  go when no longer over it, and is lost once it has risen past the height its entity gives; anyone else finds it
 *  solid. It rises while anyone stands on it, and comes back down once someone is off it. It goes when far off, and
 *  otherwise is drawn. */
void Task_Platform089(void) {
  struct PlatformSlow *platform;
  struct Sprite *s;
  s16 worldX, worldY;
  struct MapEntity *me;
  s32 i;
  u32 stoodOn = 0;
  u32 someoneOff = 0;
  platform = TASK_DATA(gCurTask);
  s = &platform->s;
  me = platform->base.me;

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y - (platform->qOffsetY >> 8);

  i = 0;
  do {
    if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && (PLAYER_AT(i).unk28 == (u32)s)) {
      stoodOn = 1;

      if (!Coll_Player_Entity_Intersection(s, worldX + (platform->qOffsetX >> 8),
                                           worldY - (platform->qOffsetY >> 8) - STAND_CHECK_UP, &PLAYER_AT(i))) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      } else {
        PLAYER_AT(i).y -= Q_STEP;

        if ((platform->qOffsetY >> 8) > me->d[3] * RISE_UNIT) {
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          PLAYER_AT(i).moveState |= MOVESTATE_DEAD;
        }
      }
    } else {
      if (!(Coll_Player_PlatformCrumbling(s, worldX, worldY - (platform->qOffsetY >> 8), &PLAYER_AT(i)) & ON_TOP)) {
        someoneOff = 1;
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (stoodOn) {
    platform->qOffsetY += Q_STEP;
  } else {
    if (someoneOff) {
      if (platform->qOffsetY != 0) {
        platform->qOffsetY -= Q_STEP;
      }
    }
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** TaskDestructor_Platforms_085_089, 0x0808E470: the platform gone, its tiles given back. */
void TaskDestructor_Platforms_085_089(struct Task *t) {
  struct PlatformSlow *platform = TASK_DATA(t);
  VramFree(platform->s.graphics.dest);
}
