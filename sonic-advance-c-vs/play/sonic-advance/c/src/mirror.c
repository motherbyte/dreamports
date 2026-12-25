// The Mirror: an enemy that slides left and right along its stretch, hurts the player it touches, and every second and
// a half stops, faces the player and shoots across. Only while it stops to shoot can the player beat it.
// Sources: SAT-R/sa1 at fdd8956, src/game/enemies/mirror.c.
#include "core.h"
#include "save.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "malloc.h"
#include "task.h"
#include "mirror.h"

u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);
u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
u32 Coll_DamagePlayer(struct StagePlayer *p);

// the player's own sprite, with the hitbox the Mirror hurts them by
extern struct PlayerSpriteInfo gUnknown_03005BE0;

// the zone it is left out of on Easy, Cosmic Angel, and Normal among the difficulties
#define ZONE_COSMIC_ANGEL 5
#define DIFFICULTY_NORMAL 0
// its sprite and the tiles it takes
#define ANIM_MIRROR 432
#define TILES_MIRROR 20
// its sprite's animations: sliding, and shooting
#define MIRROR_SLIDING 0
#define MIRROR_SHOOTING 1
// its sprite mirrored across, for facing right
#define MIRROR_X_FLIP 0x400
// how fast it slides, in 1/256 pixels a frame
#define MIRROR_SPEED 160
// the side of a tile, in pixels
#define TILE_WIDTH 8
// the frames it slides for between shots, the frames it stops for to shoot, and the one its shot leaves at
#define MIRROR_SLIDES 90
#define MIRROR_STOPS 60
#define MIRROR_SHOOTS_AT 20
// where its shot leaves from: this far in front of it, and this far above
#define SHOT_AHEAD 8
#define SHOT_ABOVE 16
// the shot's sprite and its tiles, which every shot shares
#define ANIM_MIRROR_SHOT 435
#define VRAM_MIRROR_SHOT ((void *)0x06012580)
// how fast the shot goes, in 1/256 pixels a frame
#define SHOT_SPEED 0x200
// the ways a shot goes
#define SHOT_LEFT 0
#define SHOT_RIGHT 1
// how far off the screen a shot can be before it goes
#define SHOT_MARGIN 20
// a hitbox that isn't there
#define HITBOX_INACTIVE -1

// whether one box, placed at a point, reaches over where another box starts, across and down
#define BOX_OVER_X(x1, box1, x2, box2) \
  ((x1) + box1.left <= (x2) + box2.left && ((x1) + box1.left) + (box1.right - box1.left) >= (x2) + box2.left)
#define BOX_OVER_Y(y1, box1, y2, box2) \
  ((y1) + box1.top <= (y2) + box2.top && ((y1) + box1.top) + (box1.bottom - box1.top) >= (y2) + box2.top)
#define BOX_OVER_X2(x1, box1, x2, box2) \
  ((x1) + box1.left >= (x2) + box2.left && ((x2) + box2.left) + (box2.right - box2.left) >= (x1) + box1.left)
#define BOX_OVER_Y2(y1, box1, y2, box2) \
  ((y1) + box1.top >= (y2) + box2.top && ((y2) + box2.top) + (box2.bottom - box2.top) >= (y1) + box1.top)
// whether two boxes, each placed at a point, touch
#define BOXES_TOUCH(x1, y1, box1, x2, y2, box2)                                \
  ((BOX_OVER_X(x1, box1, x2, box2) || BOX_OVER_X2(x1, box1, x2, box2)) \
   && (BOX_OVER_Y(y1, box1, y2, box2) || BOX_OVER_Y2(y1, box1, y2, box2)))

/** The Mirror's task: its entity and sprite, how far from its place it has slid and how fast it slides, both in 1/256
 *  pixels, the frames of its stop, a number nothing reads, and the frames left before it stops again. */
struct Mirror {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 slid;
  /* 0x40 */ s16 speed;
  /* 0x42 */ s16 stopFrames;
  /* 0x44 */ u16 unk44;
  /* 0x46 */ s16 wait;
};

/** A shot's task: its sprite, placed in the stage between frames, where it is across in 1/256 pixels, and its
 *  speed. */
struct MirrorShot {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 x;
  /* 0x34 */ s16 speed;
};

/** CreateEntity_Mirror, 0x0806F7B8: the Mirror's task for its entity, sliding left, and its sprite where it is in the
 *  stage. It is not made in Cosmic Angel on Easy. */
void CreateEntity_Mirror(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  if ((gCurrentLevel >> 1) != ZONE_COSMIC_ANGEL || gLoadedSaveGame.difficultyLevel == DIFFICULTY_NORMAL) {
    struct Task *t =
        TaskCreate(CODE(Task_Mirror), sizeof(struct Mirror), 0x2000, 0, CODE(TaskDestructor_EntityShared));
    struct Mirror *mirror = TASK_DATA(t);
    struct Sprite *s = &mirror->s;

    mirror->base.regionX = regionX;
    mirror->base.regionY = regionY;
    mirror->base.me = me;
    mirror->base.meX = me->x;
    mirror->base.id = id;

    mirror->speed = -MIRROR_SPEED;
    mirror->slid = 0;
    mirror->unk44 = 0;
    mirror->stopFrames = 0;
    mirror->wait = 0;

    s->x = TO_WORLD_POS(me->x, regionX);
    s->y = TO_WORLD_POS(me->y, regionY);
    SET_MAP_ENTITY_INITIALIZED(me);

    s->graphics.dest = VramMalloc(TILES_MIRROR);
    s->oamFlags = SPRITE_OAM_ORDER(18);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_MIRROR;
    s->variant = MIRROR_SLIDING;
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

/** Task_Mirror, 0x0806F8E4: the Mirror sliding between the ends of its stretch, hurting the player it touches. Once
 *  it has slid for a second and a half it faces the player and stops to shoot. It goes when both its place and its
 *  sprite are far from the camera. */
void Task_Mirror(void) {
  struct Mirror *mirror = TASK_DATA(gCurTask);
  struct Sprite *s = &mirror->s;
  struct MapEntity *me = mirror->base.me;
  s32 placeX, placeY;
  s16 x, y;

  x = TO_WORLD_POS(mirror->base.meX, mirror->base.regionX);
  y = TO_WORLD_POS(me->y, mirror->base.regionY);

  placeX = x;
  placeY = y;

  mirror->slid += mirror->speed;

  x += mirror->slid >> 8;
  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(placeX, placeY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, mirror->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (s->hitboxes[0].index != HITBOX_INACTIVE) {
    if (BOXES_TOUCH(x, y, s->hitboxes[0], gStagePlayer.x >> 8, gStagePlayer.y >> 8, gUnknown_03005BE0.s.hitboxes[0])) {
      Coll_DamagePlayer(&gStagePlayer);
    }
  }

  if ((mirror->slid >> 8) <= (s8)me->d[0] * TILE_WIDTH) {
    mirror->speed = MIRROR_SPEED;
  } else if ((mirror->slid >> 8) >= ((s8)me->d[0] + me->d[2]) * TILE_WIDTH) {
    mirror->speed = -MIRROR_SPEED;
  } else if (mirror->wait != 0) {
    mirror->wait--;
  } else {
    if ((gStagePlayer.x >> 8) > x) {
      s->frameFlags |= MIRROR_X_FLIP;
    } else {
      s->frameFlags &= ~MIRROR_X_FLIP;
    }

    mirror->wait = MIRROR_SLIDES;
    mirror->stopFrames = 0;
    s->variant = MIRROR_SHOOTING;
    gCurTask->main = CODE(Task_MirrorShoot);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_MirrorShoot, 0x0806FB34: the Mirror stopped to shoot, for a second. Its shot leaves at the 20th frame, the way
 *  it faces, and then it slides on. The player can beat it, and it goes far from the camera as while it slides. */
void Task_MirrorShoot(void) {
  struct Mirror *mirror = TASK_DATA(gCurTask);
  struct Sprite *s = &mirror->s;
  struct MapEntity *me = mirror->base.me;
  s32 placeX, placeY;
  s16 x, y;

  x = TO_WORLD_POS(mirror->base.meX, mirror->base.regionX);
  y = TO_WORLD_POS(me->y, mirror->base.regionY);

  placeX = x;
  placeY = y;

  x += mirror->slid >> 8;
  s->x = x - gStageCamera.x;
  s->y = placeY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(placeX, placeY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, mirror->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, x, y) != 0) {
    TaskDestroy(gCurTask);
    return;
  }

  if (++mirror->stopFrames == MIRROR_SHOOTS_AT) {
    if (s->frameFlags & MIRROR_X_FLIP) {
      CreateMirrorProjectile(x + SHOT_AHEAD, y - SHOT_ABOVE, SHOT_RIGHT);
    } else {
      CreateMirrorProjectile(x - SHOT_AHEAD, y - SHOT_ABOVE, SHOT_LEFT);
    }
  }

  if (mirror->stopFrames == MIRROR_STOPS) {
    s->variant = MIRROR_SLIDING;
    gCurTask->main = CODE(Task_Mirror);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** CreateMirrorProjectile, 0x0806FCB0: the task of a shot from a place, going left or right. */
void CreateMirrorProjectile(s16 x, s16 y, u8 direction) {
  struct Task *t = TaskCreate(CODE(Task_MirrorProjectile), sizeof(struct MirrorShot), 0x3000, 0, NULL);
  struct MirrorShot *shot = TASK_DATA(t);
  struct Sprite *s = &shot->s;

  if (direction != SHOT_LEFT) {
    s->x = x;
    shot->speed = SHOT_SPEED;
  } else {
    s->x = x;
    shot->speed = -SHOT_SPEED;
  }

  shot->x = x << 8;
  s->y = y;

  s->graphics.dest = VRAM_MIRROR_SHOT;
  s->oamFlags = SPRITE_OAM_ORDER(9);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_MIRROR_SHOT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(0);

  UpdateSpriteAnimation(s);
}

/** Task_MirrorProjectile, 0x0806FD4C: a frame of the shot going across, which hurts the player it touches and goes
 *  once it is off the screen. */
void Task_MirrorProjectile(void) {
  struct MirrorShot *shot = TASK_DATA(gCurTask);
  struct Sprite *s = &shot->s;
  s16 x, y;

  shot->x += shot->speed;
  s->x = shot->x >> 8;

  x = shot->s.x;
  y = shot->s.y;

  shot->s.x -= gStageCamera.x;
  shot->s.y -= gStageCamera.y;

  Coll_Player_Projectile(s, x, y);

  if ((u16)(s->x + SHOT_MARGIN) > 240 + 36 || s->y + SHOT_MARGIN < 0 || s->y > 160 + 80) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s->x = x;
  s->y = y;
}
