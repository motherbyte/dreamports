// A solid sprite platform that lowers a player standing on it by 2 pixels each frame until it leaves the camera.
#include "sinking_platform.h"
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"

#define MOVESTATE_DEAD 0x80
#define MOVESTATE_400000 0x400000
#define SPRITE_FLAG_X_FLIP 0x400
#define SPRITE_FLAG_Y_FLIP 0x800

u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);

struct SinkingPlatform {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
};

/** CreateEntity_SinkingPlatform, 0x080965BC: creates a sinking platform task for its map entity and configures sprite
 *  flipping from the first parameter. */
void CreateEntity_SinkingPlatform(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_SinkingPlatform), sizeof(struct SinkingPlatform), 0x2000, 0, NULL);
  struct SinkingPlatform *plat = TASK_DATA(t);
  struct SpriteBase *base = &plat->base;
  struct Sprite *s = &plat->s;

  base->regionX = regionX;
  base->regionY = regionY;
  base->me = me;
  base->meX = me->x;
  base->id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2680);
  s->graphics.anim = 0x250;
  s->variant = 0;
  s->frameFlags = 0x2000;

  if ((s8)me->d[0] == 1) {
    s->frameFlags |= SPRITE_FLAG_X_FLIP;
  } else if ((s8)me->d[0] == 2) {
    s->frameFlags |= SPRITE_FLAG_Y_FLIP;
  } else if ((s8)me->d[0] == 3) {
    s->frameFlags |= SPRITE_FLAG_Y_FLIP;
    s->frameFlags |= SPRITE_FLAG_X_FLIP;
  }

  s->oamFlags = 0x480;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  UpdateSpriteAnimation(s);
}

/** Task_SinkingPlatform, 0x080966D0: collides against active players, nudges standing players down 2 pixels, and
 *  draws or despawns the platform. */
void Task_SinkingPlatform(void) {
  struct SinkingPlatform *plat = TASK_DATA(gCurTask);
  struct Sprite *s = &plat->s;
  struct MapEntity *me = plat->base.me;
  s16 wx = TO_WORLD_POS(plat->base.meX, plat->base.regionX);
  s16 wy = TO_WORLD_POS(me->y, plat->base.regionY);
  s32 i;

  s->x = wx - gStageCamera.x;
  s->y = wy - gStageCamera.y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && !(PLAYER_AT(i).moveState & MOVESTATE_400000)) {
      if (Coll_Player_PlatformCrumbling(s, wx, wy, &PLAYER_AT(i)) & 8) {
        PLAYER_AT(i).y += 0x200;
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (((u16)(s->x + 128) > 496) || (s->y + 128 < 0) || (s->y > 288)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, plat->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}
