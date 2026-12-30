// Falling platform interactable in X Zone: dips slightly under a standing character, waits 30 frames once stepped
// on, then drops under gravity and releases any standing character after 32 frames.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "platform_falling.h"

u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void *CreateRoomEvent(void);
void VramFree(void *addr);

extern u8 gGameMode;
extern const s16 gSineTable[];

#define ANIM_PLATFORM_FALLING 0x23E
#define TILES_PLATFORM_FALLING 6
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8

struct RoomEvent_PlatformFalling {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 x;
  /* 0x02 */ u8 y;
  /* 0x03 */ u8 id;
  /* 0x04 */ u8 action;
};

struct PlatformFalling {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u16 timer;
  /* 0x3E */ u16 unk3E;
  /* 0x40 */ s32 qOffsetX;
  /* 0x44 */ s32 qOffsetY;
  /* 0x48 */ s16 qSpeedX;
  /* 0x4A */ s16 qSpeedY;
  /* 0x4C */ u16 weightPhase;
};

/** CreateEntity_PlatformFalling, 0x080935B0: spawns a falling platform task and initializes its sprite. */
void CreateEntity_PlatformFalling(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_PlatformFalling), sizeof(struct PlatformFalling), 0x2000, 0,
                              CODE(TaskDestructor_PlatformFalling));
  struct PlatformFalling *platform = TASK_DATA(t);
  struct Sprite *s = &platform->s;

  platform->base.regionX = regionX;
  platform->base.regionY = regionY;
  platform->base.me = me;
  platform->base.meX = me->x;

  platform->qOffsetX = 0;
  platform->qOffsetY = 0;
  platform->weightPhase = 0;
  platform->qSpeedX = 0;
  platform->qSpeedY = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_PLATFORM_FALLING);
  s->variant = 0;
  s->graphics.anim = ANIM_PLATFORM_FALLING;
  s->oamFlags = 0x480;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  UpdateSpriteAnimation(s);
}

/** Task_PlatformFalling, 0x080936B8: waits until the player lands on the platform, then switches to the countdown
 *  before falling. */
void Task_PlatformFalling(void) {
  struct PlatformFalling *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  s16 x, y;
  struct MapEntity *me = platform->base.me;
  u32 res;

  x = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  y = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;

  res = Coll_Player_PlatformCrumbling(s, x, y, &gStagePlayer);
  if ((s8)gUnknown_03005088 == 2) {
    res |= Coll_Player_PlatformCrumbling(s, x, y, &gStagePartner);
  }

  if ((res & MOVESTATE_STOOD_ON_OBJ) && (struct Sprite *)gStagePlayer.unk28 == s) {
    gCurTask->main = CODE(Task_PlatformFalling_Wait);
    platform->timer = 30;
  }

  if (gGameMode > 1) {
    platform->timer = 0;
    gCurTask->main = CODE(Task_PlatformFalling_Fall);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(x, y) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (struct Sprite *)gStagePlayer.unk28 == s)
      || ((s8)gUnknown_03005088 == 2 && (gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ)
          && (struct Sprite *)gStagePartner.unk28 == s)) {
    if (platform->weightPhase != 256) {
      platform->weightPhase += 16;
    }
  } else {
    if (platform->weightPhase != 0) {
      platform->weightPhase -= 16;
    }
  }

  s->y += gSineTable[platform->weightPhase] >> 12;
  DisplaySprite(s);
}

/** Task_PlatformFalling_Wait, 0x08093890: counts down 30 frames after the player steps on the platform, then begins
 *  falling (and emits a room event in multiplayer). */
void Task_PlatformFalling_Wait(void) {
  struct PlatformFalling *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  struct MapEntity *me = platform->base.me;
  s16 x = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  s16 y = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;

  Coll_Player_PlatformCrumbling(s, x, y, &gStagePlayer);
  if ((s8)gUnknown_03005088 == 2) {
    Coll_Player_PlatformCrumbling(s, x, y, &gStagePartner);
  }

  if (gGameMode > 1 && (s8)me->x == -3) {
    platform->timer = 0;
    gCurTask->main = CODE(Task_PlatformFalling_Fall);
  } else if (--platform->timer == 0) {
    platform->timer = 0;
    gCurTask->main = CODE(Task_PlatformFalling_Fall);

    if (gGameMode > 1) {
      struct RoomEvent_PlatformFalling *roomEvent = CreateRoomEvent();
      roomEvent->type = 1;
      roomEvent->x = platform->base.regionX;
      roomEvent->y = platform->base.regionY;
      roomEvent->id = platform->base.id;
      roomEvent->action = 1;
    }
  }

  if (IS_OUT_OF_DISPLAY_RANGE(x, y) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (struct Sprite *)gStagePlayer.unk28 == s)
      || ((s8)gUnknown_03005088 == 2 && (gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ)
          && (struct Sprite *)gStagePartner.unk28 == s)) {
    if (platform->weightPhase != 256) {
      platform->weightPhase += 16;
    }
  } else {
    if (platform->weightPhase != 0) {
      platform->weightPhase -= 16;
    }
  }

  s->y += gSineTable[platform->weightPhase] >> 12;
  DisplaySprite(s);
}

/** Task_PlatformFalling_Fall, 0x08093A90: accelerates downward under gravity, carrying standing characters for 32
 *  frames before releasing them into the air. */
void Task_PlatformFalling_Fall(void) {
  struct PlatformFalling *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  struct MapEntity *me = platform->base.me;
  s16 x, y;
  s32 i;

  platform->qSpeedY += 42;
  platform->qOffsetY += platform->qSpeedY;

  x = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  y = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y + (platform->qOffsetY >> 8);

  platform->timer++;

  i = 0;
  do {
    struct StagePlayer *p = PLAYER(i);

    if ((p->moveState & MOVESTATE_STOOD_ON_OBJ) && (struct Sprite *)p->unk28 == s) {
      if (platform->timer > 32) {
        p->moveState |= MOVESTATE_IN_AIR;
        p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        p->speedAirY = platform->qSpeedY;
      } else {
        p->x += platform->qSpeedX;
        p->y += 0x100 + platform->qSpeedY;
      }
    }

    if (platform->timer < 32) {
      Coll_Player_PlatformCrumbling(s, x, (s16)(y + (platform->qOffsetY >> 8)), p);
    }

    i++;
  } while (i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (struct Sprite *)gStagePlayer.unk28 == s)
      || ((s8)gUnknown_03005088 == 2 && (gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ)
          && (struct Sprite *)gStagePartner.unk28 == s)) {
    if (platform->weightPhase != 256) {
      platform->weightPhase += 16;
    }
  } else {
    if (platform->weightPhase != 0) {
      platform->weightPhase -= 16;
    }
  }

  s->y += gSineTable[platform->weightPhase] >> 12;
  DisplaySprite(s);
}

/** TaskDestructor_PlatformFalling, 0x08093C54: frees the falling platform's VRAM tiles. */
void TaskDestructor_PlatformFalling(struct Task *t) {
  struct PlatformFalling *platform = TASK_DATA(t);
  VramFree(platform->s.graphics.dest);
}
