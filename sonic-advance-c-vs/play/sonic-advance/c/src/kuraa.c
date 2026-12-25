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
#include "time.h"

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

  TIME(0x080734B0, 0x0807351C, placeX > gStageCamera.x + 368 ? 0x0807353Du : 0x0807351Fu, IW, IW, IW, IW, IW, EW, IW, IW,
       IW, IW, IW, IW, IW);
#ifndef MATCHING
  if (placeX <= gStageCamera.x + 368) {
    TIME(0x0807351E, 0x08073524, placeX < gStageCamera.x - 128 ? 0x0807353Du : 0x08073527u);
    if (placeX >= gStageCamera.x - 128) {
      TIME(0x08073526, 0x08073532, placeY > gStageCamera.y + 288 ? 0x0807353Du : 0x08073535u, IW);
      if (placeY <= gStageCamera.y + 288)
        TIME(0x08073534, 0x0807353A, placeY >= gStageCamera.y - 128 ? 0x0807357Du : 0x0807353Du);
    }
  }
  if (IS_OUT_OF_DISPLAY_RANGE(placeX, placeY)) {
    TIME(0x0807353C, 0x08073548, (u16)(s->x + 128) > 496 ? 0x08073561u : 0x0807354Bu, IW);
    if ((u16)(s->x + 128) <= 496) {
      TIME(0x0807354A, 0x08073552, s->y + 128 < 0 ? 0x08073561u : 0x08073555u, IW);
      if (s->y + 128 >= 0) TIME(0x08073554, 0x0807355E, s->y <= 288 ? 0x0807357Du : 0x08073561u, IW);
    }
  }
#endif
  if (IS_OUT_OF_DISPLAY_RANGE(placeX, placeY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, kuraa->base.meX);
    TIME(0x08073560, 0x0807356C, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0807356E, 0x0807356E, 0x0807367Du);
    TIME(0x0807367C, 0x08073688, BACK);
    return;
  }

  TIME(0x0807357C, 0x08073584, s->hitboxes[0].index == HITBOX_INACTIVE ? 0x08073631u : 0x08073587u, IW);
#ifndef MATCHING
  if (s->hitboxes[0].index != HITBOX_INACTIVE) {
    // the original's test of the two boxes, across and then down, each its first side against the other's
    const struct Hitbox *box = &gUnknown_03005BE0.s.hitboxes[0];
    s32 sl = worldX + s->hitboxes[0].left, sr = sl + (s->hitboxes[0].right - s->hitboxes[0].left);
    s32 st = worldY + s->hitboxes[0].top, sb = st + (s->hitboxes[0].bottom - s->hitboxes[0].top);
    s32 l = (gStagePlayer.x >> 8) + box->left, r = l + (box->right - box->left);
    s32 t = (gStagePlayer.y >> 8) + box->top, b = t + (box->bottom - box->top);
    int meet;
    TIME(0x08073586, 0x080735B2, sl > l ? 0x080735CBu : 0x080735B5u, IW, IW, IW);
    if (sl <= l) {
      TIME(0x080735B4, 0x080735C4, sr >= l ? 0x080735DFu : 0x080735C7u, IW);
      meet = sr >= l ? 1 : sl < l ? 0 : 2;
      if (sr < l) TIME(0x080735C6, 0x080735C8, sl < l ? 0x08073631u : 0x080735CBu);
    } else {
      meet = 2;
    }
    if (meet == 2) {
      TIME(0x080735CA, 0x080735DC, r < sl ? 0x08073631u : 0x080735DFu, IW);
      meet = r >= sl;
    }
    if (meet) {
      TIME(0x080735DE, 0x08073600, st > t ? 0x08073619u : 0x08073603u, IW, IW, IW);
      if (st <= t) {
        TIME(0x08073602, 0x08073612, sb >= t ? 0x0807362Bu : 0x08073615u, IW);
        meet = sb >= t ? 1 : st < t ? 0 : 2;
        if (sb < t) TIME(0x08073614, 0x08073616, st < t ? 0x08073631u : 0x08073619u);
      } else {
        meet = 2;
      }
      if (meet == 2) {
        TIME(0x08073618, 0x08073628, b < st ? 0x08073631u : 0x0807362Bu, IW);
        meet = b >= st;
      }
    }
    if (meet) TIME(0x0807362A, 0x0807362E, 0x0800C559u);
  }
#endif
  if (s->hitboxes[0].index != HITBOX_INACTIVE) {
    if (BOXES_TOUCH(worldX, worldY, s->hitboxes[0], gStagePlayer.x >> 8, gStagePlayer.y >> 8,
                    gUnknown_03005BE0.s.hitboxes[0])) {
      Coll_DamagePlayer(&gStagePlayer);
    }
  }

  TIME(0x08073630, 0x08073640, kuraa->snapFrames + 1 >= KURAA_SNAP_FRAMES ? 0x08073643u : 0x08073659u, IW, IW);
  if (++kuraa->snapFrames >= KURAA_SNAP_FRAMES) {
    s->prevVariant = 0xFF;
    s->variant = KURAA_WALKING;
    gCurTask->main = CODE(Task_KuraaInit);
    TIME(0x08073642, 0x08073656, 0x08073659u, IW, IW, IW, IW);
  }

  TIME(0x08073658, 0x0807365C, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x0807365E, 0x08073662, 0x08004159u);
  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLIP_X;
  TIME(0x08073664, 0x08073672, 0x08004159u, IW, IW);
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLIP_X;
  TIME(0x08073674, 0x08073688, BACK, IW, IW);
}
