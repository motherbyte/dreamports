// The bushes: a stretch of leaves that a character runs through, throwing up a puff of leaves near them with a
// rustle, once each time they go in.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"

// the leaves' sprite, the tiles it takes, and how many frames they last
#define ANIM_SHRUBBERY 467
#define TILES_SHRUBBERY 16
#define LEAVES_FRAMES 52
// the bush's rustle
#define SE_SHRUBBERY 178
// a character who has lost a life
#define MOVESTATE_DEAD 0x80

#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)

/** A puff of leaves' task: its sprite, the frames it has left, a few values it keeps and never reads, and where it is
 *  in the stage. */
struct ShrubberyParticles {
  /* 0x00 */ u8 unused0[0x0C];
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 framesLeft;
  /* 0x40 */ s32 unused40;
  /* 0x44 */ s32 unused44;
  /* 0x48 */ u16 unused48;
  /* 0x4C */ s32 worldX;
  /* 0x50 */ s32 worldY;
};

/** A bush's task: its entity, a sprite it never draws, and a bit for each character in it. */
struct Shrubbery {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 inside;
};

void Task_ShrubberyMain(void);
void Task_ShrubberyParticles(void);
void CreateShrubberyParticles(s16 worldX, s16 worldY);
void TaskDestructor_ShrubberyParticles(struct Task *t);

/** Task_ShrubberyMain, 0x0807622C: a frame of a bush: each living character that goes into its box throws up a puff of
 *  leaves a little about their middle, with the rustle, and isn't heard again until they leave. Off the screen the bush
 *  goes. */
void Task_ShrubberyMain(void) {
  struct Shrubbery *shrubbery = TASK_DATA(gCurTask);
  struct Sprite *s = &shrubbery->s;
  struct MapEntity *me = shrubbery->base.me;
  s32 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(shrubbery->base.meX, shrubbery->base.regionX);
  worldY = TO_WORLD_POS(me->y, shrubbery->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  i = 0;
  do {
    if (worldX <= (PLAYER_AT(i).x >> 8) && worldX + me->d[2] * 8 >= (PLAYER_AT(i).x >> 8)
        && worldY <= (PLAYER_AT(i).y >> 8) && worldY + me->d[3] * 8 >= (PLAYER_AT(i).y >> 8)) {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
        if (!((shrubbery->inside >> i) & 1)) {
          // up to 15 pixels either way across and 7 up or down: the across first, as both the console's compiler and
          // the Dreamport's work out a call's values in order
          CreateShrubberyParticles((PLAYER_AT(i).x >> 8) + (((u32)PseudoRandom32() & 0x1F00) >> 8) - 16,
                                   (PLAYER_AT(i).y >> 8) + (((u32)PseudoRandom32() & 0x0F00) >> 8) - 8);
          m4aSongNumStart(SE_SHRUBBERY);
        }

        shrubbery->inside |= 1 << i;
      }
    } else {
      shrubbery->inside &= ~(1 << i);
    }
  } while (++i < (s8)gUnknown_03005088);

  worldX -= gStageCamera.x;
  worldY -= gStageCamera.y;

  if ((u32)(worldX + 128) > 240 + 256 || worldY + 128 < 0 || worldY > 160 + 128) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, shrubbery->base.meX);
    TaskDestroy(gCurTask);
    return;
  }
}

/** CreateShrubberyParticles, 0x08076438: a puff of leaves at a place in the stage, its task and sprite. */
void CreateShrubberyParticles(s16 worldX, s16 worldY) {
  struct Task *t = TaskCreate(CODE(Task_ShrubberyParticles), sizeof(struct ShrubberyParticles), 0x3000, 0,
                              CODE(TaskDestructor_ShrubberyParticles));
  struct ShrubberyParticles *parts = TASK_DATA(t);
  struct Sprite *s = &parts->s;

  parts->unused40 = worldX * 4;
  parts->unused48 = 0;
  parts->unused44 = 1;
  parts->framesLeft = LEAVES_FRAMES;
  parts->worldX = worldX;
  parts->worldY = worldY;

  // the sprite starts at the place in the stage, as the original sets it
  s->x = worldX;
  s->y = worldY;

  s->graphics.dest = VramMalloc(TILES_SHRUBBERY);
  s->oamFlags = SPRITE_OAM_ORDER(0);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SHRUBBERY;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(0);
}

/** Task_ShrubberyParticles, 0x08076518: a frame of a puff of leaves, drawn where it is, until it's off the screen or
 *  its frames run out. */
void Task_ShrubberyParticles(void) {
  struct ShrubberyParticles *parts = TASK_DATA(gCurTask);
  struct Sprite *s = &parts->s;

  s->x = parts->worldX - gStageCamera.x;
  s->y = parts->worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (--parts->framesLeft == 0) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** CreateEntity_Shrubbery, 0x080765A4: a bush's task for its entity, its sprite's place in the stage, which it never
 *  draws. */
void CreateEntity_Shrubbery(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_ShrubberyMain), sizeof(struct Shrubbery), 0x2000, 0, NULL);
  struct Shrubbery *shrubbery = TASK_DATA(t);
  struct Sprite *s = &shrubbery->s;

  shrubbery->base.regionX = regionX;
  shrubbery->base.regionY = regionY;
  shrubbery->base.me = me;
  shrubbery->base.meX = me->x;
  shrubbery->base.id = id;
  shrubbery->inside = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);
}

/** TaskDestructor_ShrubberyParticles, 0x08076634: a puff of leaves' tiles given back. */
void TaskDestructor_ShrubberyParticles(struct Task *t) {
  struct ShrubberyParticles *parts = TASK_DATA(t);
  TIME(0x08076634, 0x08076642, 0x08006C35, IW, IW);
  VramFree(parts->s.graphics.dest);
  TIME(0x08076644, 0x08076646, BACK);
}
