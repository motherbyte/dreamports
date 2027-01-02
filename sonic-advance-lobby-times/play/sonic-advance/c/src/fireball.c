// The Fireball: a place in the stage that sends a ball of fire up every four seconds, which rises, slows, and bursts
// into sparks at the top.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"

s32 Mod(s32 num, s32 denom);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_DamagePlayer(struct StagePlayer *p);
void TaskDestructor_EntityShared(struct Task *t);

// the stage's clock, in frames
#define gStageTime gUnknown_03005120

// its sprite and the tiles it takes
#define ANIM_FIREBALL 413
#define TILES_FIREBALL 8
// the sprite drawn mirrored
#define FIREBALL_X_FLIP 0x400
// how often one comes up, in frames
#define FIREBALL_SPAWN_RATE (4 * 60)
#define MOVESTATE_DEAD 0x80

/** The place's task: its entity, a count added to the stage's clock, its entity's `x` to put back, and its region. */
struct FireballSpawner {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ s16 unk4;
  /* 0x06 */ u8 meX;
  /* 0x08 */ u16 regionX;
  /* 0x0A */ u16 regionY;
};

/** A ball of fire's task: its entity and sprite, how fast it rises, in 256ths of a pixel, where it is in the stage,
 *  and how high it started. */
struct Fireball {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s16 qSpeedY;
  /* 0x3E */ s16 worldX;
  /* 0x40 */ s16 worldY;
  /* 0x44 */ s32 startY;
};

void Task_Fireball(void);
void Task_FireballUpdateRise(void);
void Task_FireballExtinguish(void);
void CreateFireballSparks(s16 screenX, s16 screenY);

/** Task_Fireball, 0x08070B9C: the place sending a ball of fire up from 24 pixels under it, at 6 pixels a frame, each
 *  time the stage's clock reaches four seconds more, and going when it's far off. */
void Task_Fireball(void) {
  struct FireballSpawner *spawner = TASK_DATA(gCurTask);
  struct MapEntity *me = spawner->me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(spawner->meX, spawner->regionX);
  worldY = TO_WORLD_POS(me->y, spawner->regionY);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spawner->meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Mod(gStageTime + spawner->unk4, FIREBALL_SPAWN_RATE) == 0) {
    struct Task *t =
      TaskCreate(CODE(Task_FireballUpdateRise), sizeof(struct Fireball), 0x2000, 0, CODE(TaskDestructor_EntityShared));
    struct Fireball *fireball = TASK_DATA(t);
    struct Sprite *s = &fireball->s;
    fireball->base.regionX = spawner->regionX;
    fireball->base.regionY = spawner->regionY;
    fireball->base.me = spawner->me;
    fireball->base.meX = spawner->meX;
    fireball->qSpeedY = -0x600;
    fireball->worldX = worldX;
    fireball->worldY = worldY + 24;
    fireball->startY = fireball->worldY;

    s->x = TO_WORLD_POS(me->x, spawner->regionX);
    s->y = TO_WORLD_POS(me->y, spawner->regionY);

    SET_MAP_ENTITY_INITIALIZED(me);

    s->graphics.dest = VramMalloc(TILES_FIREBALL);
    s->oamFlags = SPRITE_OAM_ORDER(18);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_FIREBALL;
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = SPRITE_PRIORITY(2);

    UpdateSpriteAnimation(s);
  }
}

/** Task_FireballUpdateRise, 0x08070D24: the ball of fire rising, a quarter of a pixel a frame slower each frame,
 *  hurting the player it touches, drawn twice, once mirrored, and bursting into sparks once it stops rising. */
void Task_FireballUpdateRise(void) {
  struct Fireball *fireball = TASK_DATA(gCurTask);
  struct Sprite *s = &fireball->s;
  struct MapEntity *me = fireball->base.me;

  s->x = fireball->worldX - gStageCamera.x;
  fireball->qSpeedY += 0x40;
  fireball->worldY += fireball->qSpeedY >> 8;
  s->y = fireball->worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fireball->worldX, fireball->startY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
#ifndef MATCHING
    // with the bugs fixed a ball of fire going leaves its entity as it is, where the cartridge gives it back to the
    // map while its place is still there, which lets a second place join the first (fireball.js)
    if (!sa_fixes_on())
#endif
    SET_MAP_ENTITY_NOT_INITIALIZED(me, fireball->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    if (Coll_Player_Entity_Intersection(s, fireball->worldX, fireball->worldY, &gStagePlayer)) {
      Coll_DamagePlayer(&gStagePlayer);
    }
  }

  if (fireball->qSpeedY >= 0) {
    CreateFireballSparks(fireball->worldX, fireball->worldY - 16);
    s->prevVariant = 0xFF;
    s->variant = 1;
    gCurTask->main = CODE(Task_FireballExtinguish);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->frameFlags |= FIREBALL_X_FLIP;
  DisplaySprite(s);
  s->frameFlags &= ~FIREBALL_X_FLIP;
}

/** CreateEntity_Fireball, 0x080710F0: the place's task for its entity on the map. */
void CreateEntity_Fireball(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Fireball), sizeof(struct FireballSpawner), 0x2000, 0, NULL);
  struct FireballSpawner *spawner = TASK_DATA(t);

  spawner->me = me;
  spawner->unk4 = 0;
  spawner->meX = me->x;
  spawner->regionX = regionX;
  spawner->regionY = regionY;

  SET_MAP_ENTITY_INITIALIZED(me);
}
