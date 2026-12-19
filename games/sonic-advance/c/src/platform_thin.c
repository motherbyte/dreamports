// The thin platforms: one that swings to and fro along a line, carrying whoever stands on it, and one that holds a
// moment once stood on and then falls. Both dip a little under a character's weight.
#include "core.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"
#include "platforms.h"

// the platform's tiles, and its sprite in the ring-collecting game, whatever the zone
#define TILES_PLATFORM_THIN 18
#define ANIM_PLATFORM_THIN 463
// the game where players collect rings against each other
#define GAME_MODE_COLLECT_RINGS 6
// what the solid check says of a player standing on it
#define ON_TOP 0x8
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_IA_OVERRIDE 0x400000
// the stage turned upside down
#define GRAVITY_IS_INVERTED (gStageFlags & 0x80)
// an entity another console in the link has set off already
#define MAP_ENTITY_SET_OFF_ELSEWHERE -3
// what tells the other consoles a platform has changed
#define ROOMEVENT_PLATFORM_CHANGE 1
// a character flying or boosting, and walking
#define CHARSTATE_FLYING 14
#define CHARSTATE_WALKING 4
// how far a platform dips under a character, and how fast a falling one speeds up
#define DIP_MAX 0x100
#define DIP_STEP 0x10
#define FALL_GRAVITY 42
#define gStageTime gUnknown_03005120

/** The platform's task: its entity and sprite, the phase of its swing or the frames of its wait and fall, how far it
 *  has moved from its place, in 256ths of a pixel, how fast it swings or falls, and how far it dips. */
struct PlatformThin {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u16 phase;
  /* 0x40 */ s32 qOffsetX;
  /* 0x44 */ s32 qOffsetY;
  /* 0x48 */ s16 rateX;
  /* 0x4A */ s16 rateY;
  /* 0x4C */ u16 dip;
};

/** What a console tells the others of a platform that has changed: which region its entity is in, which entity, and
 *  what it does. */
struct RoomEventPlatform {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 x;
  /* 0x02 */ u8 y;
  /* 0x03 */ u8 id;
  /* 0x04 */ u8 action;
};

extern const s16 gSineTable[];
extern const u16 gUnknown_080B8504[];   // each level's thin platform

u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void *CreateRoomEvent(void);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void VramFree(void *addr);

#define SIN(angle) (gSineTable[(angle)])

/** CreateEntity_PlatformThin, 0x08023FC8: the task of a platform that swings, for its entity, along its width or, when
 *  that's the smaller, its height, starting the other way when the entity's number for that way is below 0, and its
 *  sprite, the zone's own. */
void CreateEntity_PlatformThin(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_PlatformThin), sizeof(struct PlatformThin), 0x2010, 0,
                              CODE(TaskDestructor_PlatformThin));
  struct PlatformThin *platform = TASK_DATA(t);
  struct SpriteBase *base = &platform->base;
  struct Sprite *s = &platform->s;

  base->regionX = regionX;
  base->regionY = regionY;
  base->me = me;
  base->meX = me->x;
  base->id = id;

  platform->qOffsetX = 0;
  platform->qOffsetY = 0;
  platform->dip = 0;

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

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_PLATFORM_THIN);

  s->variant = 0;

  if (gGameMode != GAME_MODE_COLLECT_RINGS) {
    s->graphics.anim = gUnknown_080B8504[gCurrentLevel];
  } else {
    s->graphics.anim = ANIM_PLATFORM_THIN;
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

/** Task_PlatformThin, 0x0802414C: a frame of the swinging platform: moved along its sine as the stage's time goes on,
 *  carrying each character standing on it by as much, and solid for each one nothing else holds. It goes when far off,
 *  and otherwise dips under the player or the partner and is drawn. */
void Task_PlatformThin(void) {
  s32 movedX = 0;
  s32 movedY = 0;
  s32 i = 0;
  struct PlatformThin *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  struct MapEntity *me = platform->base.me;
  s16 worldX, worldY;

#ifndef MATCHING
  TIME(0x0802414C, 0x08024182, platform->rateX != 0 ? 0x08024185u : 0x080241B3u, IW, IW, IW, IW);
#endif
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
#ifndef MATCHING
    TIME(0x08024184, 0x080241B0, 0x080241B3u, IW, IW, IW, IW,
         (u32)&gSineTable[platform->rateX * ((gStageTime + platform->phase) & 0xFF) & 0x3FF], IW);
#endif
  }

#ifndef MATCHING
  TIME(0x080241B2, 0x080241BC, platform->rateY != 0 ? 0x080241BFu : 0x080241EFu, IW);
#endif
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
#ifndef MATCHING
    TIME(0x080241BE, 0x080241EC, 0x080241EFu, IW, IW, IW, IW,
         (u32)&gSineTable[platform->rateY * ((gStageTime + platform->phase) & 0xFF) & 0x3FF], IW);
#endif
  }

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = worldX - gStageCamera.x + (platform->qOffsetX >> 8);
  s->y = worldY - gStageCamera.y + (platform->qOffsetY >> 8);

#ifndef MATCHING
  TIME(0x080241EE, 0x0802422A, 0x0802422Du, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
#endif
  i = 0;
  do {
    struct StagePlayer *p = PLAYER(i);

#ifndef MATCHING
    TIME(0x0802422C, 0x08024232, i == 0 ? 0x08024237u : 0x08024235u);
    if (i != 0) TIME(0x08024234, 0x08024234, 0x08024237u);
    TIME(0x08024236, 0x08024240, (p->moveState & MOVESTATE_STOOD_ON_OBJ) ? 0x08024243u : 0x0802429Du, IW);
    if (p->moveState & MOVESTATE_STOOD_ON_OBJ)
      TIME(0x08024242, 0x08024246, p->unk28 == (u32)s ? 0x08024249u : 0x0802429Du, IW);
#endif
    if ((p->moveState & MOVESTATE_STOOD_ON_OBJ) && (p->unk28 == (u32)s)) {
      p->x += movedX;

#ifndef MATCHING
      TIME(0x08024248, 0x0802424E, 0x08024251u, IW, IW);
      TIME(0x08024250, 0x0802425A, GRAVITY_IS_INVERTED ? 0x08024291u : 0x0802425Du, IW);
#endif
      if (!GRAVITY_IS_INVERTED) {
        p->y += +0x100 + movedY;
#ifndef MATCHING
        TIME(0x0802425C, 0x08024262, 0x08024295u, IW);
        TIME(0x08024294, 0x0802429A, 0x0802429Du, IW);
#endif
      } else {
        p->y += -0x200 + movedY;
#ifndef MATCHING
        TIME(0x08024290, 0x0802429A, 0x0802429Du, IW, IW);
#endif
      }
    }

#ifndef MATCHING
    TIME(0x0802429C, 0x080242A6, (p->moveState & MOVESTATE_IA_OVERRIDE) ? 0x080242C9u : 0x080242A9u);
#endif
    if (!(p->moveState & MOVESTATE_IA_OVERRIDE)) {
#ifndef MATCHING
      TIME(0x080242A8, 0x080242C6, 0x0800B2BDu, IW, IW);
#endif
      Coll_Player_PlatformCrumbling(s, worldX + (platform->qOffsetX >> 8), worldY + (platform->qOffsetY >> 8), p);
    }
#ifndef MATCHING
    TIME(0x080242C8, 0x080242D6, (i + 1) < (s8)gUnknown_03005088 ? 0x0802422Du : 0x080242D9u, IW);
#endif
  } while (++i < (s8)gUnknown_03005088);

#ifndef MATCHING
  TIME(0x080242D8, 0x080242E8, worldX > gStageCamera.x + 368 ? 0x0802430Du : 0x080242EBu, IW);
  if (!(worldX > gStageCamera.x + 368)) {
    TIME(0x080242EA, 0x080242F0, worldX < gStageCamera.x - 128 ? 0x0802430Du : 0x080242F3u);
    if (!(worldX < gStageCamera.x - 128)) {
      TIME(0x080242F2, 0x08024302, worldY > gStageCamera.y + 288 ? 0x0802430Du : 0x08024305u, IW);
      if (!(worldY > gStageCamera.y + 288))
        TIME(0x08024304, 0x0802430A, worldY < gStageCamera.y - 128 ? 0x0802430Du : 0x08024355u);
    }
  }
  if (worldX > gStageCamera.x + 368 || worldX < gStageCamera.x - 128 || worldY > gStageCamera.y + 288
      || worldY < gStageCamera.y - 128) {
    TIME(0x0802430C, 0x0802431A, (u16)(s->x + 128) > 496 ? 0x08024333u : 0x0802431Du, IW);
    if (!((u16)(s->x + 128) > 496)) {
      TIME(0x0802431C, 0x08024324, (s->y + 128) < 0 ? 0x08024333u : 0x08024327u, IW);
      if (!((s->y + 128) < 0))
        TIME(0x08024326, 0x08024330, s->y > 288 ? 0x08024333u : 0x08024355u, IW);
    }
  }
#endif
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
#ifndef MATCHING
    TIME(0x08024332, 0x0802433E, 0x08001621u, IW, IW, IW);
#endif
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
#ifndef MATCHING
    TIME(0x08024340, 0x08024340, 0x08024405u);
    TIME(0x08024404, 0x08024412, BACK);
#endif
    return;
  }

#ifndef MATCHING
  TIME(0x08024354, 0x08024360, (gStagePlayer.moveState & MOVESTATE_IA_OVERRIDE) ? 0x080243FFu : 0x08024363u, IW);
#endif
  if (!(gStagePlayer.moveState & MOVESTATE_IA_OVERRIDE)) {
#ifndef MATCHING
    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
      TIME(0x08024362, 0x08024368, 0x0802436Bu);
      TIME(0x0802436A, 0x0802436E, 0x0802438Bu, IW);
    } else {
      TIME(0x08024362, 0x08024368, (gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) ? 0x0802436Bu : 0x08024371u);
      if (gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)
        TIME(0x0802436A, 0x0802436E, 0x08024371u, IW);
      TIME(0x08024370, 0x08024378, (s8)gUnknown_03005088 == 2 ? 0x0802437Bu : 0x080243A9u, IW);
      if ((s8)gUnknown_03005088 == 2) {
        TIME(0x0802437A, 0x08024382, (gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ) ? 0x08024385u : 0x080243A9u, IW);
        if (gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ)
          TIME(0x08024384, 0x08024388, gStagePartner.unk28 == (u32)s ? 0x0802438Bu : 0x080243A9u, IW);
      }
    }
#endif
    if (((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s))
        || (((s8)gUnknown_03005088 == 2) && (gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ)
            && (gStagePartner.unk28 == (u32)s))) {
#ifndef MATCHING
      if (platform->dip != DIP_MAX) TIME(0x0802438A, 0x08024398, 0x0802439Bu, IW);
      else TIME(0x0802438A, 0x08024398, 0x080243BBu, IW);
#endif
      if (platform->dip != DIP_MAX) {
        platform->dip += DIP_STEP;
#ifndef MATCHING
        TIME(0x0802439A, 0x0802439E, 0x080243B9u);
        TIME(0x080243B8, 0x080243B8, 0x080243BBu, IW);
#endif
      }
    } else {
#ifndef MATCHING
      if (platform->dip != 0) TIME(0x080243A8, 0x080243B2, 0x080243B5u, IW);
      else TIME(0x080243A8, 0x080243B2, 0x080243BBu, IW);
#endif
      if (platform->dip != 0) {
        platform->dip -= DIP_STEP;
#ifndef MATCHING
        TIME(0x080243B4, 0x080243B6, 0x080243B9u);
        TIME(0x080243B8, 0x080243B8, 0x080243BBu, IW);
#endif
      }
    }

#ifndef MATCHING
    TIME(0x080243BA, 0x080243C4, GRAVITY_IS_INVERTED ? 0x080243E9u : 0x080243C7u, IW);
#endif
    if (!GRAVITY_IS_INVERTED) {
      s->y += SIN(platform->dip) >> 12;
#ifndef MATCHING
      TIME(0x080243C6, 0x080243DE, 0x080243FFu, IW, (u32)&gSineTable[platform->dip], IW, IW);
#endif
    } else {
      s->y -= SIN(platform->dip) >> 12;
#ifndef MATCHING
      TIME(0x080243E8, 0x080243FC, 0x080243FFu, IW, (u32)&gSineTable[platform->dip], IW, IW);
#endif
    }
  }

#ifndef MATCHING
  TIME(0x080243FE, 0x08024402, 0x08004159u);
#endif
  DisplaySprite(s);
#ifndef MATCHING
  TIME(0x08024404, 0x08024412, BACK);
#endif
}

/** CreateEntity_PlatformThin_Falling, 0x08024418: the task of a platform that falls once stood on, for its entity,
 *  and its sprite, the zone's own. */
void CreateEntity_PlatformThin_Falling(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_PlatformThin_Falling), sizeof(struct PlatformThin), 0x2000, 0,
                              CODE(TaskDestructor_PlatformThin));
  struct PlatformThin *platform = TASK_DATA(t);
  struct SpriteBase *base = &platform->base;
  struct Sprite *s = &platform->s;

  base->regionX = regionX;
  base->regionY = regionY;
  base->me = me;
  base->meX = me->x;
  base->id = id;

  platform->qOffsetX = 0;
  platform->qOffsetY = 0;
  platform->dip = 0;
  platform->rateX = 0;
  platform->rateY = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_PLATFORM_THIN);

  s->variant = 0;

  if (gGameMode != GAME_MODE_COLLECT_RINGS) {
    s->graphics.anim = gUnknown_080B8504[gCurrentLevel];
  } else {
    s->graphics.anim = ANIM_PLATFORM_THIN;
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

/** Task_PlatformThin_Falling, 0x08024544: a frame of the platform before it falls: solid for the player and the
 *  partner, and once either stands on it, half a second's wait. In a linked game it falls at once when another console
 *  has set it off. It goes when far off, and otherwise dips under the player or the partner and is drawn. */
void Task_PlatformThin_Falling(void) {
  struct PlatformThin *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  struct MapEntity *me = platform->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if ((Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePlayer) & ON_TOP)
      || (Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePartner) & ON_TOP)) {
    gCurTask->main = CODE(Task_802473C);
    platform->phase = 30;
  }
  if (gGameMode > 1 && ((s8)me->x == MAP_ENTITY_SET_OFF_ELSEWHERE)) {
    platform->phase = 0;
    gCurTask->main = CODE(Task_802492C);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s))
      || (((s8)gUnknown_03005088 == 2) && (gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ)
          && (gStagePartner.unk28 == (u32)s))) {
    if (platform->dip != DIP_MAX) {
      platform->dip += DIP_STEP;
    }
  } else {
    if (platform->dip != 0) {
      platform->dip -= DIP_STEP;
    }
  }

  s->y += SIN(platform->dip) >> 12;

  DisplaySprite(s);
}

/** Task_802473C, 0x0802470C: a frame of the platform's wait before it falls: solid for the player and the partner,
 *  and falling when the wait is over, which a linked game tells the other consoles, or at once when another console
 *  has set it off. It goes when far off, and otherwise dips under the player or the partner and is drawn. */
void Task_802473C(void) {
  struct PlatformThin *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  struct MapEntity *me = platform->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePlayer);
  Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePartner);

  if (gGameMode > 1 && ((s8)me->x == MAP_ENTITY_SET_OFF_ELSEWHERE)) {
    platform->phase = 0;
    gCurTask->main = CODE(Task_802492C);
  } else if (--platform->phase == 0) {
    platform->phase = 0;
    gCurTask->main = CODE(Task_802492C);

    if (gGameMode > 1) {
      struct RoomEventPlatform *roomEvent = CreateRoomEvent();
      roomEvent->type = ROOMEVENT_PLATFORM_CHANGE;
      roomEvent->x = platform->base.regionX;
      roomEvent->y = platform->base.regionY;
      roomEvent->id = platform->base.id;
      roomEvent->action = 1;
    }
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s))
      || (((s8)gUnknown_03005088 == 2) && (gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ)
          && (gStagePartner.unk28 == (u32)s))) {
    if (platform->dip != DIP_MAX) {
      platform->dip += DIP_STEP;
    }
  } else {
    if (platform->dip != 0) {
      platform->dip -= DIP_STEP;
    }
  }

  s->y += SIN(platform->dip) >> 12;

  DisplaySprite(s);
}

/** Task_802492C, 0x080248FC: a frame of the platform falling, faster each frame, carrying whoever stands on it for
 *  32 frames, while it's still solid, then letting them fall too. A player flying on it stops. It goes once off the
 *  screen, and otherwise dips under the player or the partner and is drawn. */
void Task_802492C(void) {
  s32 i = 0;
  struct PlatformThin *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  s16 worldX, worldY;
  struct MapEntity *me;
  me = platform->base.me;

  platform->rateY += FALL_GRAVITY;
  platform->qOffsetY += platform->rateY;

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + (platform->qOffsetY >> 8);

  platform->phase++;

  i = 0;
  do {
    struct StagePlayer *p = PLAYER(i);

    if ((p->moveState & MOVESTATE_STOOD_ON_OBJ) && (p->unk28 == (u32)s)) {
      if ((s8)gStagePlayer.unk40 == CHARSTATE_FLYING) {
        Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
        gStagePlayer.unk40 = CHARSTATE_WALKING;
      }

      if (platform->phase > 32) {
        p->moveState |= MOVESTATE_IN_AIR;
        p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        p->speedAirY = platform->rateY;
      } else {
        p->x += platform->rateX;
        p->y += platform->rateY + 0x100;
      }
    }

    if (platform->phase < 32) {
      Coll_Player_PlatformCrumbling(s, worldX, worldY + (platform->qOffsetY >> 8), p);
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s))
      || (((s8)gUnknown_03005088 == 2) && (gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ)
          && (gStagePartner.unk28 == (u32)s))) {
    if (platform->dip != DIP_MAX) {
      platform->dip += DIP_STEP;
    }
  } else {
    if (platform->dip != 0) {
      platform->dip -= DIP_STEP;
    }
  }

  s->y += SIN(platform->dip) >> 12;

  DisplaySprite(s);
}

/** TaskDestructor_PlatformThin, 0x08024AEC: the platform gone, its tiles given back. */
void TaskDestructor_PlatformThin(struct Task *t) {
  struct PlatformThin *platform = TASK_DATA(t);
  VramFree(platform->s.graphics.dest);
}
