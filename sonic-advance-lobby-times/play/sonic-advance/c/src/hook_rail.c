// The hook rail: a hook on a rail that a character grabs and rides along, at the speed they came with.
#include "core.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"

// its hook, and the one Egg Rocket's rails have, and the tiles each takes
#define ANIM_HOOK_RAIL 504
#define ANIM_HOOK_RAIL_EGG_ROCKET 569
#define TILES_HOOK_RAIL 6
// the zone whose rails have their own hook
#define ZONE_EGG_ROCKET 3

#define SE_HOOK_RAIL 180
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
// how the character looks carried
#define CHARSTATE_CARRIED 38
// where the character hangs under the hook, in pixels
#define HOOK_PLAYER_OFFSET_X 6
#define HOOK_PLAYER_OFFSET_Y 36

// where its sprite is from the character it carries, across
#define HOOK_SPRITE_OFFSET_X 5
// how far the rail that goes right takes it, and how far the one that goes left does before its lower rail, in pixels
#define HOOK_RAIL_LENGTH 480
#define HOOK_RAIL_UP_LENGTH 244
// how the character looks let go, walking
#define CHARSTATE_WALK 4

#define ABS(value) ((value) >= 0 ? (value) : -(value))

/** Where the link says a player is, in a multiplayer game. */
struct HookSio {
  /* 0x00 */ u16 unk0;
  /* 0x02 */ s16 x;
  /* 0x04 */ s16 y;
};
#ifdef MATCHING
/** The link's register, whose two bits say which player this console is. */
struct HookSioBits {
  u16 baudRate : 2;
  u16 si : 1;
  u16 sd : 1;
  u16 id : 2;
};
#define HOOK_SIO_ID (((volatile struct HookSioBits *)0x04000128)->id)
#else
#define HOOK_SIO_ID ((u32)((REG_READ16(REG_SIOCNT) >> 4) & 3))
#endif

extern u8 gGameMode;
void m4aSongNumStop(u16 n);
void Task_HookRail_Shared0(void);
void Task_HookRail_Shared1(void);

/** The hook's task: its entity and sprite, how fast it goes and gets faster, in 256ths of a pixel, where the
 *  character grabbed it, and whether it has come to the lower rail. */
struct HookRail {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 unk3C;
  /* 0x40 */ s32 qAcceleration;
  /* 0x44 */ s32 unk44;
  /* 0x48 */ s32 qStartX;
  /* 0x4C */ s32 qVelocity;
  /* 0x50 */ u8 hitLowerRail;
};

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 offsetY);

void Task_HookRail_Type0(void);
void Task_HookRail_Type1(void);
void Task_HookRail_Type0_2(void);
void Task_HookRail_Type1_2(void);
void Task_HookRail_Type2(void);
void sub_8087678(struct Task *t);   // TaskDestructor_HookRail, in secret_base_objects.c

/** CreateEntity_HookRail, 0x080862CC: the hook's task for its entity on the map, of the kind its first number says,
 *  still, and its sprite where it is in the stage. */
void CreateEntity_HookRail(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct Sprite *s;
  struct HookRail *hookRail;
#ifdef MATCHING
  register TaskMain main asm("r0");
#else
  TaskMain main;
#endif

  // the original makes the hooks that go either way with one call, and the still ones with another
  if ((s8)me->d[0] == 1) {
    main = CODE(Task_HookRail_Type1);
    goto create;
  }
  if ((s8)me->d[0] == 2) {
    main = CODE(Task_HookRail_Type2);
  create:
    t = TaskCreate(main, sizeof(struct HookRail), 0x2000, 0, CODE(sub_8087678));
  } else {
    t = TaskCreate(CODE(Task_HookRail_Type0), sizeof(struct HookRail), 0x2000, 0, CODE(sub_8087678));
  }

  hookRail = TASK_DATA(t);
  s = &hookRail->s;

  hookRail->base.regionX = regionX;
  hookRail->base.regionY = regionY;
  hookRail->base.me = me;
  hookRail->base.meX = me->x;
  hookRail->base.id = id;

  hookRail->unk3C = 0;
  hookRail->qAcceleration = 0;
  hookRail->unk44 = 0;
  hookRail->qVelocity = 0;
  hookRail->hitLowerRail = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  if ((gCurrentLevel >> 1) == ZONE_EGG_ROCKET) {
    s->graphics.dest = VramMalloc(TILES_HOOK_RAIL);
    s->graphics.anim = ANIM_HOOK_RAIL_EGG_ROCKET;
    s->variant = 0;
  } else {
    s->graphics.dest = VramMalloc(TILES_HOOK_RAIL);
    s->graphics.anim = ANIM_HOOK_RAIL;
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

/** Task_HookRail_Type1, 0x08086418: a hook that goes right, waiting: the player who touches it hangs 36 pixels under
 *  it and 6 to its left, and it starts at their speed, a pixel a frame or more. Off the screen it goes. */
void Task_HookRail_Type1(void) {
  struct HookRail *hookRail = TASK_DATA(gCurTask);
  struct Sprite *s = &hookRail->s;
  struct MapEntity *me = hookRail->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(hookRail->base.meX, hookRail->base.regionX);
  worldY = TO_WORLD_POS(hookRail->base.me->y, hookRail->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    if (!(gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) || (gStagePlayer.unk28 == (u32)s)) {
      if (Coll_Player_Entity_Intersection(s, worldX, worldY, &gStagePlayer)) {
        Player_TransitionCancelFlyingAndBoost(&gStagePlayer);

        gStagePlayer.moveState = MOVESTATE_IA_OVERRIDE;
        gStagePlayer.speedAirY = 0;
        gStagePlayer.unk40 = CHARSTATE_CARRIED;

        gStagePlayer.y = (worldY + HOOK_PLAYER_OFFSET_Y) << 8;
        gStagePlayer.x = (worldX - HOOK_PLAYER_OFFSET_X) << 8;

        hookRail->qAcceleration = ABS(gStagePlayer.speedGroundX);

        if (hookRail->qAcceleration < 0x100) {
          hookRail->qAcceleration = 0x100;
        }
        hookRail->unk44 = 0;
        hookRail->qStartX = gStagePlayer.x;

        gStagePlayer.unk14 = 0;

        PlayerSetHeight(&gStagePlayer, 14);
        gStagePlayer.unkE = 6;
        gStagePlayer.unkF = 14;

        m4aSongNumStart(SE_HOOK_RAIL);

        gCurTask->main = CODE(Task_HookRail_Type1_2);

        gStagePlayer.moveState |= gStagePlayer.moveState | MOVESTATE_STOOD_ON_OBJ;
        gStagePlayer.unk28 = (u32)s;

        gStagePlayer.itemEffect |= gStagePlayer.itemEffect | ITEM_EFFECT_HELD;
      }
    }
  }

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
      gStagePlayer.unk28 = 0;
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    }

    SET_MAP_ENTITY_NOT_INITIALIZED(me, hookRail->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** Task_HookRail_Type0, 0x08086854: a hook that goes left, waiting: the player who touches it hangs 36 pixels under
 *  it, and it starts at their speed. Off the screen it goes. */
void Task_HookRail_Type0(void) {
  struct HookRail *hookRail = TASK_DATA(gCurTask);
  struct Sprite *s = &hookRail->s;
  struct MapEntity *me = hookRail->base.me;
  s16 worldX, worldY;
  s16 screenX, screenY;

  worldX = TO_WORLD_POS(hookRail->base.meX, hookRail->base.regionX);
  worldY = TO_WORLD_POS(hookRail->base.me->y, hookRail->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  screenX = s->x;
  screenY = s->y;

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    if (!(gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) || (gStagePlayer.unk28 == (u32)s)) {
      if (Coll_Player_Entity_Intersection(s, worldX, worldY, &gStagePlayer)) {
        hookRail->qAcceleration = -ABS(gStagePlayer.speedGroundX);
        hookRail->unk44 = 0;

        gStagePlayer.y = (worldY + HOOK_PLAYER_OFFSET_Y) << 8;
        gStagePlayer.x = worldX << 8;
        hookRail->qStartX = gStagePlayer.x;

        Player_TransitionCancelFlyingAndBoost(&gStagePlayer);

        gStagePlayer.moveState = MOVESTATE_IA_OVERRIDE;

        gStagePlayer.unk14 = 0;
        gStagePlayer.speedAirY = 0;
        gStagePlayer.unk40 = CHARSTATE_CARRIED;

        PlayerSetHeight(&gStagePlayer, 14);
        gStagePlayer.unkE = 6;
        gStagePlayer.unkF = 14;

        m4aSongNumStart(SE_HOOK_RAIL);

        gCurTask->main = CODE(Task_HookRail_Type0_2);

        gStagePlayer.moveState |= gStagePlayer.moveState | MOVESTATE_STOOD_ON_OBJ;
        gStagePlayer.unk28 = (u32)s;

        gStagePlayer.itemEffect |= gStagePlayer.itemEffect | ITEM_EFFECT_HELD;
      }
    }
  }

  if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
      gStagePlayer.unk28 = 0;
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    }

    SET_MAP_ENTITY_NOT_INITIALIZED(me, hookRail->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** Task_HookRail_Shared0, 0x08086D5C: a hook left at the end of a rail that goes right, 480 pixels along and 240
 *  down from its entity, until it's off the screen. */
void Task_HookRail_Shared0(void) {
  struct HookRail *hookRail = TASK_DATA(gCurTask);
  struct Sprite *s = &hookRail->s;
  struct MapEntity *me = hookRail->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(hookRail->base.meX, hookRail->base.regionX);
  worldY = TO_WORLD_POS(hookRail->base.me->y, hookRail->base.regionY);

  s->x = worldX - gStageCamera.x + 480;
  s->y = worldY - gStageCamera.y + 240;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
      gStagePlayer.unk28 = 0;
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    }

    SET_MAP_ENTITY_NOT_INITIALIZED(me, hookRail->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** Task_HookRail_Shared1, 0x08086E0C: a hook left at the end of a rail that goes left, 240 pixels down from its
 *  entity, until it's off the screen. */
void Task_HookRail_Shared1(void) {
  struct HookRail *hookRail = TASK_DATA(gCurTask);
  struct Sprite *s = &hookRail->s;
  struct MapEntity *me = hookRail->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(hookRail->base.meX, hookRail->base.regionX);
  worldY = TO_WORLD_POS(hookRail->base.me->y, hookRail->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + 240;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
      gStagePlayer.unk28 = 0;
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    }

    SET_MAP_ENTITY_NOT_INITIALIZED(me, hookRail->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** Task_HookRail_Type1_2, 0x0808658C: a hook going right and down its rail with the player under it, faster each
 *  frame. After 480 pixels it lets them go, walking at its speed. With the player dead it goes on alone until it has
 *  gone 480 pixels. In a multiplayer game its sprite follows where the link says this player is. Off the screen it
 *  goes. */
void Task_HookRail_Type1_2(void) {
  struct HookRail *hookRail = TASK_DATA(gCurTask);
  struct Sprite *s = &hookRail->s;
  struct MapEntity *me = hookRail->base.me;
  s16 worldX, worldY;
  s32 qWorldX, qWorldY;
  s16 screenX, screenY;

  worldX = TO_WORLD_POS(hookRail->base.meX, hookRail->base.regionX);
  worldY = TO_WORLD_POS(hookRail->base.me->y, hookRail->base.regionY);

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    if ((s8)gStagePlayer.unk40 != CHARSTATE_CARRIED) {
      Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
      gStagePlayer.unk40 = CHARSTATE_CARRIED;
    }

    gStagePlayer.speedAirY = 0;
    if (((gStagePlayer.x - hookRail->qStartX) >> 8) > HOOK_RAIL_LENGTH) {
      m4aSongNumStop(SE_HOOK_RAIL);
      Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
      gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
      gStagePlayer.unk40 = CHARSTATE_WALK;

      PlayerSetHeight(&gStagePlayer, 14);
      gStagePlayer.unkE = 6;
      gStagePlayer.unkF = 14;

      gCurTask->main = CODE(Task_HookRail_Shared0);

      gStagePlayer.speedGroundX = hookRail->qAcceleration;

      gStagePlayer.y -= 0xA00;
      gStagePlayer.unk14 = 0;
      gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;

      if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
        gStagePlayer.unk28 = 0;
        gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      }
    } else {
      hookRail->qAcceleration += 0x10;
      hookRail->qVelocity += hookRail->qAcceleration;

      qWorldX = worldX << 8;
      qWorldX -= HOOK_PLAYER_OFFSET_X << 8;
      gStagePlayer.x = qWorldX + hookRail->qVelocity;
      qWorldY = (worldY << 8) + (HOOK_PLAYER_OFFSET_Y << 8);
      gStagePlayer.y = qWorldY + (hookRail->qVelocity >> 1);
      Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
      gStagePlayer.unk40 = CHARSTATE_CARRIED;
    }

    if (gGameMode > 1) {
      struct HookSio *recv = (struct HookSio *)&gMultiSioRecv[HOOK_SIO_ID * 5];
      s->x = (recv->x - gStageCamera.x) + HOOK_SPRITE_OFFSET_X;
      s->y = (recv->y - gStageCamera.y) - HOOK_PLAYER_OFFSET_Y;
    } else {
      s->x = (gStagePlayer.x >> 8) - gStageCamera.x + HOOK_SPRITE_OFFSET_X;
      s->y = (gStagePlayer.y >> 8) - gStageCamera.y - HOOK_PLAYER_OFFSET_Y;
    }

    screenX = (gStagePlayer.x >> 8) - gStageCamera.x + HOOK_SPRITE_OFFSET_X;
    screenY = (gStagePlayer.y >> 8) - gStageCamera.y - HOOK_PLAYER_OFFSET_Y;
  } else {
    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
      gStagePlayer.unk28 = 0;
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    }

    hookRail->qAcceleration += 0x10;
    hookRail->qVelocity += hookRail->qAcceleration;

    s->x = (worldX + (hookRail->qVelocity >> 8)) - gStageCamera.x;
    s->y = (worldY + ((hookRail->qVelocity >> 8) >> 1)) - gStageCamera.y;

    screenX = s->x;
    screenY = s->y;

    if ((hookRail->qVelocity >> 8) > HOOK_RAIL_LENGTH) {
      m4aSongNumStop(SE_HOOK_RAIL);
      gCurTask->main = CODE(Task_HookRail_Shared0);

      if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
        gStagePlayer.unk28 = 0;
        gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      }
    }
  }

  if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
      gStagePlayer.unk28 = 0;
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    }

    SET_MAP_ENTITY_NOT_INITIALIZED(me, hookRail->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** Task_HookRail_Type0_2, 0x080869C8: a hook going left and up its rail with the player under it, up to 6 pixels a
 *  frame, until 244 pixels on it comes to the lower rail, which takes it right and down until it lets them go,
 *  walking at its speed. With the player dead it goes the same way alone. In a multiplayer game its sprite follows
 *  where the link says this player is. Off the screen it goes. */
void Task_HookRail_Type0_2(void) {
  struct HookRail *hookRail = TASK_DATA(gCurTask);
  struct Sprite *s = &hookRail->s;
  struct MapEntity *me = hookRail->base.me;
  s16 worldX, worldY;
  s16 screenX, screenY;

  worldX = TO_WORLD_POS(hookRail->base.meX, hookRail->base.regionX);
  worldY = TO_WORLD_POS(hookRail->base.me->y, hookRail->base.regionY);

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    s32 qWorldX, qWorldY;
    if ((s8)gStagePlayer.unk40 != CHARSTATE_CARRIED) {
      Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
      gStagePlayer.unk40 = CHARSTATE_CARRIED;
    }

    gStagePlayer.speedAirY = 0;

    if (hookRail->hitLowerRail) {
      hookRail->qAcceleration += 0x14;
      hookRail->qVelocity += hookRail->qAcceleration;

      qWorldX = worldX << 8;
      qWorldX -= HOOK_PLAYER_OFFSET_X << 8;
      gStagePlayer.x = qWorldX + hookRail->qVelocity;
      qWorldY = (worldY + 276) << 8;
      qWorldY += (hookRail->qVelocity >> 1);
      gStagePlayer.y = qWorldY;
      s->y = worldY + ((hookRail->qVelocity >> 1) >> 8) - gStageCamera.y + 240;

      if ((hookRail->qVelocity >> 8) > 2) {
        m4aSongNumStop(SE_HOOK_RAIL);
        Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
        gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
        gStagePlayer.unk40 = CHARSTATE_WALK;

        PlayerSetHeight(&gStagePlayer, 14);
        gStagePlayer.unkE = 6;
        gStagePlayer.unkF = 14;

        gCurTask->main = CODE(Task_HookRail_Shared1);

        gStagePlayer.speedGroundX = hookRail->qAcceleration;

        gStagePlayer.y -= 0xA00;
        s->y = worldY + ((hookRail->qVelocity >> 1) >> 8) - gStageCamera.y + 120;
        gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;

        if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
          gStagePlayer.unk28 = 0;
          gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        }
      }
    } else {
      s32 qWorldX, qWorldY;
      hookRail->qAcceleration -= 9;

      if (hookRail->qAcceleration < -0x600) {
        hookRail->qAcceleration = -0x600;
      }

      hookRail->qVelocity += hookRail->qAcceleration;

      qWorldX = worldX << 8;
      qWorldX -= HOOK_PLAYER_OFFSET_X << 8;
      qWorldX += hookRail->qVelocity;
      gStagePlayer.x = qWorldX;
      qWorldY = (worldY + 38) << 8;
      qWorldY -= (hookRail->qVelocity >> 1);
      gStagePlayer.y = qWorldY;
      s->y = worldY - ((hookRail->qVelocity >> 1) >> 8) - gStageCamera.y;

      if (((gStagePlayer.x - hookRail->qStartX) >> 8) < -HOOK_RAIL_UP_LENGTH) {
        hookRail->hitLowerRail = 1;
      }
    }

    if (gGameMode > 1) {
      struct HookSio *recv = (struct HookSio *)&gMultiSioRecv[HOOK_SIO_ID * 5];
      s->x = (recv->x - gStageCamera.x) + HOOK_SPRITE_OFFSET_X;
      s->y = (recv->y - gStageCamera.y) - HOOK_PLAYER_OFFSET_Y;
    } else {
      s->x = (gStagePlayer.x >> 8) - gStageCamera.x + HOOK_SPRITE_OFFSET_X;
      s->y = (gStagePlayer.y >> 8) - gStageCamera.y - HOOK_PLAYER_OFFSET_Y;
    }

    screenX = (gStagePlayer.x >> 8) - gStageCamera.x + HOOK_SPRITE_OFFSET_X;
    screenY = (gStagePlayer.y >> 8) - gStageCamera.y - HOOK_PLAYER_OFFSET_Y;
  } else {
    if (hookRail->hitLowerRail) {
      hookRail->qAcceleration += 0x14;
      hookRail->qVelocity += hookRail->qAcceleration;

      s->y = (worldY + ((hookRail->qVelocity >> 8) >> 1)) - gStageCamera.y + 240;

      if ((hookRail->qVelocity >> 8) > 2) {
        m4aSongNumStop(SE_HOOK_RAIL);
        gCurTask->main = CODE(Task_HookRail_Shared1);

        if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
          gStagePlayer.unk28 = 0;
          gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        }
      }
    } else {
      hookRail->qAcceleration -= 9;

      if (hookRail->qAcceleration < -0x600) {
        hookRail->qAcceleration = -0x600;
      }

      hookRail->qVelocity += hookRail->qAcceleration;

      if ((((worldX << 8) + hookRail->qVelocity - hookRail->qStartX) >> 8) < -HOOK_RAIL_UP_LENGTH) {
        hookRail->hitLowerRail = 1;
      }

      screenX = s->x;
      screenY = s->y;
      s->y = worldY - ((hookRail->qVelocity >> 1) >> 8) - gStageCamera.y;
    }

    s->x = worldX + (hookRail->qVelocity >> 8) - gStageCamera.x;

    screenX = s->x;
    screenY = s->y;
  }

  if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
      gStagePlayer.unk28 = 0;
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    }

    SET_MAP_ENTITY_NOT_INITIALIZED(me, hookRail->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}
