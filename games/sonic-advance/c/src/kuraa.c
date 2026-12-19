// The Kuraa: Ice Mountain's crab, which walks to and fro along its stretch of ground a quarter of a pixel a frame.
// Away from the ends of its stretch it stops now and then to snap its claws for two seconds, when touching them
// hurts the player, then walks on and won't snap again for 500 frames spent walking. Its sprite is its left half,
// drawn again mirrored for its right.
// Sources: SAT-R/sa1 at fdd8956, src/game/enemies/kuraa.c.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "kuraa.h"

extern struct PlayerSpriteInfo gUnknown_03005BE0;   // the player's body sprite

u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
u32 Coll_DamagePlayer(struct StagePlayer *p);
void TaskDestructor_EntityShared(struct Task *t);

// its sprite and the tiles it takes
#define ANIM_KURAA 425
#define TILES_KURAA 15
// its sprite's animations: walking, and snapping its claws
#define KURAA_WALKING 0
#define KURAA_SNAPPING 1
// the mirrored half drawn turned the other way round
#define SPRITE_FLIP_X 0x400
// a hitbox that isn't there
#define HITBOX_INACTIVE -1
// how far it walks a frame, in 256ths of a pixel
#define KURAA_SPEED 0x40
// a tile's width in pixels
#define TILE_WIDTH 8
// the frames it snaps for, and the frames it then walks before it can snap again
#define KURAA_SNAP_FRAMES 120
#define KURAA_REST_FRAMES 500

// a box's sides from where its sprite is
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
// whether two boxes touch: across, then down, each with either one first
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

/** The Kuraa's task: its entity and sprite, how far it has walked from its place in 256ths of a pixel, its speed,
 *  the frames of its snap, a number it clears and never reads, and the frames left before it can snap again. */
struct Kuraa {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 walked;
  /* 0x40 */ s16 speed;
  /* 0x42 */ s16 snapFrames;
  /* 0x44 */ s16 unused44;
  /* 0x46 */ s16 rest;
};

/** CreateEntity_Kuraa, 0x080731EC: the Kuraa's task for its entity, walking left, and its sprite where it is in the
 *  stage, with its own tiles, drawn eighteenth with priority 2. */
void CreateEntity_Kuraa(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_KuraaInit), sizeof(struct Kuraa), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  struct Kuraa *kuraa = TASK_DATA(t);
  struct Sprite *s = &kuraa->s;

  kuraa->base.regionX = regionX;
  kuraa->base.regionY = regionY;
  kuraa->base.me = me;
  kuraa->base.meX = me->x;
  kuraa->base.id = id;

  kuraa->speed = -KURAA_SPEED;
  kuraa->walked = 0;
  kuraa->unused44 = 0;
  kuraa->snapFrames = 0;
  kuraa->rest = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_KURAA);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_KURAA;
  s->variant = KURAA_WALKING;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
}

/** Task_KuraaInit, 0x08073310: the Kuraa walking along its stretch, turning at either end. In between, once it has
 *  walked its 500 frames since it last snapped, it stops to snap its claws. It goes once its place and its sprite
 *  are both off the screen, and when the player beats it. */
void Task_KuraaInit(void) {
  struct Kuraa *kuraa = TASK_DATA(gCurTask);
  struct Sprite *s = &kuraa->s;
  struct MapEntity *me = kuraa->base.me;
  s16 worldX, worldY;
  s32 placeX, placeY;

  worldX = TO_WORLD_POS(kuraa->base.meX, kuraa->base.regionX);
  worldY = TO_WORLD_POS(me->y, kuraa->base.regionY);

  placeX = worldX;
  placeY = worldY;

  kuraa->walked += kuraa->speed;

  worldX = worldX + (kuraa->walked >> 8);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(placeX, placeY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, kuraa->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if ((kuraa->walked >> 8) <= (s8)me->d[0] * TILE_WIDTH) {
    kuraa->speed = +KURAA_SPEED;
  } else if ((kuraa->walked >> 8) >= ((s8)me->d[0] + me->d[2]) * TILE_WIDTH) {
    kuraa->speed = -KURAA_SPEED;
  } else if (kuraa->rest != 0) {
    kuraa->rest--;
  } else {
    kuraa->snapFrames = 0;
    kuraa->rest = KURAA_REST_FRAMES;
    s->prevVariant = 0xFF;
    s->variant = KURAA_SNAPPING;
    gCurTask->main = CODE(Task_80737A8);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLIP_X;
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLIP_X;
}

/** Task_80737A8, 0x080734B0: the Kuraa snapping its claws where it stopped for 120 frames, hurting the player who
 *  touches them while their box is out, then walking again. It can't be beaten while it snaps. It goes once its
 *  place and its sprite are both off the screen. */
void Task_80737A8(void) {
  struct Kuraa *kuraa = TASK_DATA(gCurTask);
  struct Sprite *s = &kuraa->s;
  struct MapEntity *me = kuraa->base.me;
  s16 worldX, worldY;
  s32 placeX, placeY;

  worldX = TO_WORLD_POS(kuraa->base.meX, kuraa->base.regionX);
  worldY = TO_WORLD_POS(me->y, kuraa->base.regionY);

  placeX = worldX;
  placeY = worldY;

  worldX = worldX + (kuraa->walked >> 8);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(placeX, placeY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, kuraa->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (s->hitboxes[0].index != HITBOX_INACTIVE) {
    if (BOXES_TOUCH(worldX, worldY, s->hitboxes[0], gStagePlayer.x >> 8, gStagePlayer.y >> 8,
                    gUnknown_03005BE0.s.hitboxes[0])) {
      Coll_DamagePlayer(&gStagePlayer);
    }
  }

  if (++kuraa->snapFrames >= KURAA_SNAP_FRAMES) {
    s->prevVariant = 0xFF;
    s->variant = KURAA_WALKING;
    gCurTask->main = CODE(Task_KuraaInit);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLIP_X;
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLIP_X;
}
