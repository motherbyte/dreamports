// The torch: Angel Island's burning torch, and in Cosmic Angel the lights of its floating fields, one or two side by
// side. It only burns where it stands.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/torch.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "torch.h"
#include "time_objects.h"

// Angel Island's torch, and Cosmic Angel's single light and pair of lights, each with the tiles it takes
#define ANIM_TORCH 558
#define TILES_TORCH 15
#define ANIM_FIELD_LIGHT 511
#define TILES_FIELD_LIGHT 4
#define ANIM_FIELD_LIGHTS 512
#define TILES_FIELD_LIGHTS 8
// the zone and the act that show the lights: the sixth zone, and the Chao hunt's fourth stage
#define LEVEL_TO_ZONE(level) ((level) >> 1)
#define ZONE_6 5
#define ACT_CHAO_HUNT_D 17
// a hitbox that isn't there
#define HITBOX_INACTIVE -1

/** The torch's task: its entity and its sprite. */
struct Torch {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
};

/** CreateEntity_Torch, 0x0808EDD0: the torch's task for its entity and its sprite where it is in the stage, the
 *  torch's own or, in Cosmic Angel, one light or two as its entity's first number says. */
void CreateEntity_Torch(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_TorchMain), sizeof(struct Torch), 0x2000, 0, CODE(TaskDestructor_Torch));
  struct Torch *torch = TASK_DATA(t);
  struct Sprite *s = &torch->s;

  torch->base.regionX = regionX;
  torch->base.regionY = regionY;
  torch->base.me = me;
  torch->base.meX = me->x;
  torch->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  if (LEVEL_TO_ZONE(gCurrentLevel) == ZONE_6 || gCurrentLevel == ACT_CHAO_HUNT_D) {
    if ((s8)me->d[0] != 0) {
      s->graphics.dest = VramMalloc(TILES_FIELD_LIGHT);
      s->graphics.anim = ANIM_FIELD_LIGHT;
      s->variant = 0;
    } else {
      s->graphics.dest = VramMalloc(TILES_FIELD_LIGHTS);
      s->graphics.anim = ANIM_FIELD_LIGHTS;
      s->variant = 0;
    }
  } else {
    s->graphics.dest = VramMalloc(TILES_TORCH);
    s->graphics.anim = ANIM_TORCH;
    s->variant = 0;
  }

  s->oamFlags = SPRITE_OAM_ORDER(28);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_TorchMain, 0x0808EEF4: the torch drawn where it is on the screen, a frame further through its burning, and
 *  gone once it's too far off the screen. */
void Task_TorchMain(void) {
  struct Torch *torch = TASK_DATA(gCurTask);
  struct Sprite *s = &torch->s;
  struct MapEntity *me = torch->base.me;
  s16 x, y;

  x = TO_WORLD_POS(torch->base.meX, torch->base.regionX);
  y = TO_WORLD_POS(me->y, torch->base.regionY);

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;

  TIME(0x0808EEF4, 0x0808EF3C, (u16)(s->x + 128) > 240 + 256 ? 0x0808EF53u : 0x0808EF3Fu, IW, IW, IW, IW, IW, EW, IW,
       IW, IW, IW, IW);
  TIME_RANGE(s->x, s->y, 0x0808EF3E, 0x0808EF46, 1, 0x0808EF48, 0x0808EF50, 0, 0x0808EF53u, 0x0808EF69u);
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, torch->base.meX);
    TIME(0x0808EF52, 0x0808EF5A, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0808EF5C, 0x0808EF5C, 0x0808EF75u);
    TIME(0x0808EF74, 0x0808EF78, BACK);
    return;
  }

  TIME(0x0808EF68, 0x0808EF6C, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x0808EF6E, 0x0808EF72, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0808EF74, 0x0808EF78, BACK);
}

/** TaskDestructor_Torch, 0x0808EF7C: the torch's tiles given back. */
void TaskDestructor_Torch(struct Task *t) {
  struct Torch *torch = TASK_DATA(t);
  VramFree(torch->s.graphics.dest);
}
