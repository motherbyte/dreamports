// The Fireball's end: the ball of fire bursting at the top of its rise, falling back as it goes out, and the two
// sparks it throws off to either side, which arc down and hurt the player they touch.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "fireball_sparks.h"
#include "extra_hooks.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_DamagePlayer(struct StagePlayer *p);
u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);

// the sparks' sprite, and the place in video memory kept for its tiles
#define ANIM_FIREBALL_SPARK 414
#define TILES_FIREBALL_SPARK ((void *)(OBJ_VRAM0 + 0x2580))
// how many sparks a ball of fire throws off
#define NUM_SPARKS 2
// the sprite drawn mirrored
#define FIREBALL_X_FLIP 0x400
#define MOVESTATE_DEAD 0x80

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

/** A spark's task: its sprite, where it is across the stage and how fast it moves that way, in quarters of a pixel,
 *  and how fast it falls, in 256ths of a pixel. */
struct FireballSpark {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s16 qX;
  /* 0x32 */ u16 qSpeedX;
  /* 0x34 */ s16 qSpeedY;
  /* 0x36 */ u16 unk36;
};

/** Task_FireballExtinguish, 0x08070E68: the ball of fire after its burst, falling back a quarter of a pixel a frame
 *  faster each frame and still hurting the player it touches, drawn twice, once mirrored, until it falls 2 pixels a
 *  frame, when it goes. */
void Task_FireballExtinguish(void) {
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

  // gone without giving its entity back to the map
  if (fireball->qSpeedY >= 0x200) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->frameFlags |= FIREBALL_X_FLIP;
  DisplaySprite(s);
  s->frameFlags &= ~FIREBALL_X_FLIP;
}

/** CreateFireballSparks, 0x08070F90: the two sparks of a ball of fire's burst, at a place in the stage, 8 pixels to
 *  its right and to its left, thrown up 2 pixels a frame and off that way a pixel and a half a frame. */
void CreateFireballSparks(s16 screenX, s16 screenY) {
  struct Task *t;
  struct FireballSpark *spark;
  struct Sprite *s;
  s32 i;

  for (i = 0; i < NUM_SPARKS; i++) {
    t = TaskCreate(CODE(Task_FireballSpark), sizeof(struct FireballSpark), 0x3000, 0, NULL);
    spark = TASK_DATA(t);
    s = &spark->s;

    spark->qX = screenX * 4;
    spark->qSpeedY = -0x200;
    spark->qSpeedX = 6;

    if (i != 0) {
      s32 otherWay = -spark->qSpeedX;
      spark->qSpeedX = otherWay;
      s->x = screenX - 8;
    } else {
      spark->qX = screenX * 4;
      s->x = screenX + 8;
    }

    s->y = screenY;

#ifndef MATCHING
    // with the bugs fixed a spark keeps its place across the stage in full, its upper half in the word nothing else
    // uses, where the cartridge keeps it in 16 bits, which go round past 8191 pixels (fireball.js)
    if (sa_fixes_on()) {
      spark->unk36 = (u32)(screenX * 4) >> 16;
    }
#endif

    s->graphics.dest = TILES_FIREBALL_SPARK;
    s->oamFlags = SPRITE_OAM_ORDER(9);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_FIREBALL_SPARK;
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

/** Task_FireballSpark, 0x0807104C: a spark moving off to its side and falling a little faster each frame, hurting
 *  the player it touches, and going once it's off the screen. */
void Task_FireballSpark(void) {
  struct FireballSpark *spark = TASK_DATA(gCurTask);
  struct Sprite *s = &spark->s;
  s16 oldWorldX, oldWorldY;
  s32 worldX;

#ifndef MATCHING
  // with the bugs fixed the spark's place across the stage is kept and moved in full (fireball.js)
  if (sa_fixes_on()) {
    s32 wide = (s32)(((u32)spark->unk36 << 16) | (u16)spark->qX) + (s16)spark->qSpeedX;
    spark->qX = wide;
    spark->unk36 = (u32)wide >> 16;
  } else
#endif
  spark->qX += spark->qSpeedX;

  worldX = spark->qX;
#ifndef MATCHING
  if (sa_fixes_on()) {
    worldX = (s32)(((u32)spark->unk36 << 16) | (u16)spark->qX);
  }
#endif
  if (worldX < 0) {
    worldX += 3;
  }

  s->x = worldX >> 2;

  spark->qSpeedY += 40;
  s->y += spark->qSpeedY >> 8;
  oldWorldX = spark->s.x;
  oldWorldY = spark->s.y;

  Coll_Player_Projectile(s, oldWorldX, oldWorldY);

  // from the stage to the screen
  spark->s.x -= gStageCamera.x;
  spark->s.y -= gStageCamera.y;

  if (((u16)(s->x + 20) > 240 + 36) || (s->y + 20 < 0) || (s->y > DISPLAY_HEIGHT + 80)) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s->x = oldWorldX;
  s->y = oldWorldY;
}
