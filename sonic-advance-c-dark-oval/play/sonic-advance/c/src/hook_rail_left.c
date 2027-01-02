// The hook rail that goes down to the left: a hook that a character grabs and rides along, at the speed they came
// with. The rails to the right, and the task made for each entity, are in hook_rail.c.
#include "core.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"
#include "time_hook_rail_left.h"

#define SE_HOOK_RAIL 180
#define MOVESTATE_FACING_LEFT 0x1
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
// the same as it goes, and where its sprite is from the character it carries, across
#define HOOK_LEFT_PLAYER_OFFSET_Y 38
#define HOOK_LEFT_SPRITE_OFFSET_X 4
// how far the rail takes it, in pixels
#define HOOK_RAIL_LENGTH 480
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

void Task_HookRail_Type2(void);
void Task_HookRail_Type2Go(void);
void Task_HookRail_Type2End(void);

/** Task_HookRail_Type2, 0x08086EAC: a hook that goes down to the left, still: a character who touches it hangs from
 *  it and it starts, with its sound. It goes when far off. */
void Task_HookRail_Type2(void) {
  struct HookRail *hookRail = TASK_DATA(gCurTask);
  struct Sprite *s = &hookRail->s;
  struct MapEntity *me = hookRail->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(hookRail->base.meX, hookRail->base.regionX);
  worldY = TO_WORLD_POS(hookRail->base.me->y, hookRail->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK_FROM(at, 0x08086EAC);
#define HOOK_TIME                                                                                                      \
  (TIME_IF(HOOK_WAITS_ALIVE, !(gStagePlayer.moveState & MOVESTATE_DEAD))                                               \
   | TIME_IF(HOOK_WAITS_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)                                     \
   | TIME_IF(HOOK_WAITS_ON_THIS, gStagePlayer.unk28 == (u32)s) | TIME_PLACE(worldX, worldY, s->x, s->y))
  TIME_WALK(hookWaitsRuns, at, HOOK_TIME);
  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    if (!(gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) || (gStagePlayer.unk28 == (u32)s)) {
#ifdef MATCHING
      if (Coll_Player_Entity_Intersection(s, worldX, worldY, &gStagePlayer))
#else
      bool32 takes = Coll_Player_Entity_Intersection(s, worldX, worldY, &gStagePlayer);

      TIME_WALK(hookWaitsRuns, at,
                TIME_IF(HOOK_WAITS_TAKES, takes) | TIME_IF(HOOK_WAITS_LEFTWARD, gStagePlayer.speedGroundX < 0)
                    | HOOK_TIME);
      if (takes)
#endif
      {
        hookRail->qAcceleration = ABS(gStagePlayer.speedGroundX);
        hookRail->unk44 = 0;

        gStagePlayer.y = ((worldY + HOOK_LEFT_PLAYER_OFFSET_Y) << 8);
        gStagePlayer.x = (worldX << 8);
        hookRail->qStartX = gStagePlayer.x;
        gStagePlayer.unk14 = 0;

        Player_TransitionCancelFlyingAndBoost(&gStagePlayer);

        TIME_WALK(hookWaitsRuns, at, 0);
        gStagePlayer.moveState = (MOVESTATE_IA_OVERRIDE | MOVESTATE_FACING_LEFT);
        gStagePlayer.speedAirY = 0;
        gStagePlayer.unk40 = CHARSTATE_CARRIED;

        STAND_UP(&gStagePlayer);

        TIME_WALK(hookWaitsRuns, at, 0);
        m4aSongNumStart(SE_HOOK_RAIL);

        gCurTask->main = CODE(Task_HookRail_Type2Go);

        gStagePlayer.moveState |= gStagePlayer.moveState | MOVESTATE_STOOD_ON_OBJ;
        gStagePlayer.unk28 = (u32)s;

        gStagePlayer.itemEffect |= gStagePlayer.itemEffect | ITEM_EFFECT_HELD;
        TIME_WALK(hookWaitsRuns, at, HOOK_TIME);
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
    TIME_WALK(hookWaitsRuns, at, 0);
    return;
  }

  DisplaySprite(s);
  TIME_WALK(hookWaitsRuns, at, 0);
#undef HOOK_TIME
}

/** Task_HookRail_Type2Go, 0x08087014: the hook going down its rail to the left, faster each frame, with its character
 *  under it, whom it lets go of at the end. */
void Task_HookRail_Type2Go(void)
{
  struct HookRail *hookRail = TASK_DATA(gCurTask);
  struct Sprite *s = &hookRail->s;
  struct MapEntity *me = hookRail->base.me;
  s16 worldX, worldY;
  s32 qWorldX, qWorldY;
  s16 screenX, screenY;

  worldX = TO_WORLD_POS(hookRail->base.meX, hookRail->base.regionX);
  worldY = TO_WORLD_POS(hookRail->base.me->y, hookRail->base.regionY);

  TIME_WALK_FROM(at, 0x08087014);
  // past the end of the rail: the player, or with them dead the hook alone
  TIME_WALK(hookGoesRuns, at,
            TIME_IF(HOOK_GOES_ALIVE, !(gStagePlayer.moveState & MOVESTATE_DEAD))
                | TIME_IF(HOOK_GOES_CARRIED, (s8)gStagePlayer.unk40 == CHARSTATE_CARRIED)
                | TIME_IF(HOOK_GOES_END,
                          (gStagePlayer.moveState & MOVESTATE_DEAD)
                              ? ((hookRail->qStartX - ((worldX << 8) - hookRail->qVelocity - hookRail->qAcceleration - 0x10)) >> 8) > 480
                              : ((hookRail->qStartX - gStagePlayer.x) >> 8) > HOOK_RAIL_LENGTH));
  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    if ((s8)gStagePlayer.unk40 != CHARSTATE_CARRIED) {
      Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
      gStagePlayer.unk40 = CHARSTATE_CARRIED;
      TIME_WALK(hookGoesRuns, at,
                TIME_IF(HOOK_GOES_END, ((hookRail->qStartX - gStagePlayer.x) >> 8) > HOOK_RAIL_LENGTH));
    }

    gStagePlayer.speedAirY = 0;
    if (((hookRail->qStartX - gStagePlayer.x) >> 8) > HOOK_RAIL_LENGTH) {
      m4aSongNumStop(SE_HOOK_RAIL);
      TIME_WALK(hookGoesRuns, at, 0);
      Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
      TIME_WALK(hookGoesRuns, at, 0);
      gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
      gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
      gStagePlayer.unk40 = CHARSTATE_WALK;

      STAND_UP(&gStagePlayer);

      gCurTask->main = CODE(Task_HookRail_Type2End);

      gStagePlayer.speedGroundX = -hookRail->qAcceleration;

      gStagePlayer.y -= 0x200;
      gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;

      TIME_WALK(hookGoesRuns, at,
                TIME_IF(HOOK_GOES_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)
                    | TIME_IF(HOOK_GOES_ON_THIS, gStagePlayer.unk28 == (u32)s) | TIME_IF(HOOK_GOES_MULTI, gGameMode > 1));
      if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
        gStagePlayer.unk28 = 0;
        gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      }
    } else {
      hookRail->qAcceleration += 0x10;
      hookRail->qVelocity += hookRail->qAcceleration;

      qWorldX = ((worldX + HOOK_PLAYER_OFFSET_X) << 8);
      gStagePlayer.x = qWorldX - hookRail->qVelocity;
      qWorldY = ((worldY << 8) + (HOOK_LEFT_PLAYER_OFFSET_Y << 8));
      gStagePlayer.y = qWorldY + (hookRail->qVelocity >> 1);
      Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
      gStagePlayer.unk40 = CHARSTATE_CARRIED;
      TIME_WALK(hookGoesRuns, at, TIME_IF(HOOK_GOES_MULTI, gGameMode > 1));
    }

    if (gGameMode > 1) {
      struct HookSio *sioData = (struct HookSio *)&gMultiSioRecv[HOOK_SIO_ID * 5];
      s->x = (sioData->x - gStageCamera.x) - HOOK_LEFT_SPRITE_OFFSET_X;
      s->y = (sioData->y - gStageCamera.y) - 36;
    } else {
      s->x = (gStagePlayer.x >> 8) - gStageCamera.x - HOOK_LEFT_SPRITE_OFFSET_X;
      s->y = (gStagePlayer.y >> 8) - gStageCamera.y - HOOK_PLAYER_OFFSET_Y;
    }

    screenX = (gStagePlayer.x >> 8) - gStageCamera.x - HOOK_LEFT_SPRITE_OFFSET_X;
    screenY = (gStagePlayer.y >> 8) - gStageCamera.y - HOOK_PLAYER_OFFSET_Y;
  } else {
    hookRail->qAcceleration += 0x10;
    hookRail->qVelocity += hookRail->qAcceleration;

    s->x = (worldX - ((hookRail->qVelocity >> 8))) - gStageCamera.x;
    s->y = (worldY + ((hookRail->qVelocity >> 8) >> 1)) - gStageCamera.y;

    screenX = s->x;
    screenY = s->y;

    if (((hookRail->qStartX - ((worldX << 8) - hookRail->qVelocity)) >> 8) > 480) {
      m4aSongNumStop(SE_HOOK_RAIL);
      gCurTask->main = CODE(Task_HookRail_Type2End);

      TIME_WALK(hookGoesRuns, at,
                TIME_IF(HOOK_GOES_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)
                    | TIME_IF(HOOK_GOES_ON_THIS, gStagePlayer.unk28 == (u32)s));
      if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
        gStagePlayer.unk28 = 0;
        gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      }
    }
  }

  TIME_WALK(hookGoesRuns, at,
            TIME_IF(HOOK_GOES_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)
                | TIME_IF(HOOK_GOES_ON_THIS, gStagePlayer.unk28 == (u32)s) | TIME_PLACE(worldX, worldY, screenX, screenY));
  if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
      gStagePlayer.unk28 = 0;
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    }

    SET_MAP_ENTITY_NOT_INITIALIZED(me, hookRail->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(hookGoesRuns, at, 0);
    return;
  }

  DisplaySprite(s);
  TIME_WALK(hookGoesRuns, at, 0);
}

/** Task_HookRail_Type2End, 0x080872CC: the hook at the lower end of the rail to the left, until it is far off. */
void Task_HookRail_Type2End(void)
{
  struct HookRail *hookRail = TASK_DATA(gCurTask);
  struct Sprite *s = &hookRail->s;
  struct MapEntity *me = hookRail->base.me;
  s16 worldX, worldY;
  s16 screenX, screenY;

  worldX = TO_WORLD_POS(hookRail->base.meX, hookRail->base.regionX);
  worldY = TO_WORLD_POS(hookRail->base.me->y, hookRail->base.regionY);

  s->x = worldX - gStageCamera.x - 480;
  s->y = worldY - gStageCamera.y + 240;

  TIME_WALK_FROM(at, 0x080872CC);
  TIME_WALK(hookEndsRuns, at,
            TIME_IF(HOOK_ENDS_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)
                | TIME_IF(HOOK_ENDS_ON_THIS, gStagePlayer.unk28 == (u32)s) | TIME_PLACE(worldX, worldY, s->x, s->y));
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
      gStagePlayer.unk28 = 0;
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    }

    SET_MAP_ENTITY_NOT_INITIALIZED(me, hookRail->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(hookEndsRuns, at, 0);
    return;
  }

  DisplaySprite(s);
  TIME_WALK(hookEndsRuns, at, 0);
}
